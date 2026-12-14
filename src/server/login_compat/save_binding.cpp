#include "save_binding.hpp"
#include "recovery_path.hpp"
#include <cmath>
#include <stdexcept>
#include <utility>

namespace ep45::world {
SessionOwner::RuntimePreparationProvider make_save_preparation(SaveInputs inputs) {
    if (!inputs.dispatcher || !inputs.observations || !inputs.database_id ||
        !inputs.recovery_directory.is_absolute() ||
        (inputs.database.server != "127.0.0.1" && inputs.database.server != "localhost") ||
        inputs.services.cache_mutex || inputs.services.recovery_path ||
        !inputs.services.state || !inputs.services.lifecycle || !inputs.services.ack_router ||
        !inputs.services.other || !inputs.services.failure)
        throw std::invalid_argument("Incomplete isolated SQL save dependencies");
    auto directory = inputs.recovery_directory;
    inputs.services.recovery_path = [directory](game::VerticalWorldSession& session) {
        if (!session.world_user() || !session.character() ||
            session.world_user()->actor.account_id()!=session.account_id())
            throw std::logic_error("Recovery identity unavailable");
        return runtime::reserve_recovery_path(directory,session.account_id(),
                                              session.world_user()->actor.id());
    };
    auto observations = inputs.observations;
    auto lifecycle = std::move(inputs.services.lifecycle);
    inputs.services.lifecycle = [observations,lifecycle=std::move(lifecycle)](game::VerticalWorldSession& session) {
        auto ports = lifecycle(session);
        auto diagnostic = std::move(ports.diagnostic);
        ports.diagnostic = [observations,diagnostic=std::move(diagnostic)](std::string_view message) noexcept {
            observations->diagnostic_events.fetch_add(1,std::memory_order_relaxed);
            // The actual diagnostic handler must be safe on the DB executor.
            try { if(diagnostic) diagnostic(message); } catch (...) {}
        };
        return ports;
    };
    auto dispatcher = std::move(inputs.dispatcher);
    auto provider = game::vertical_world_session_sql_account_preparation_provider(
        *dispatcher,std::move(inputs.database),inputs.database_id,"PS_GameData",std::move(inputs.services));
    return [dispatcher,provider=std::move(provider)](
        game::VerticalWorldSession::Strand strand,asio::any_io_executor database,
        game::VerticalWorldSession::Registry& registry,SessionOwner::Runtime& runtime,
        std::shared_ptr<game::VerticalWorldSession> session) {
        return provider(std::move(strand),std::move(database),registry,runtime,std::move(session));
    };
}
game::UserPosition live_save_position(game::VerticalWorldSession& session, game::Actor& actor) {
    if (!session.world_user() || &session.world_user()->actor != &actor ||
        actor.account_id()!=session.account_id() || session.admission().location!=4 ||
        !session.admission().zone || !session.admission().zone->users)
        throw std::logic_error("Save requires actual admitted actor");
    auto& zone=*session.admission().zone;
    if (!zone.map || zone.map->settings.id!=session.zone_entry().map ||
        zone.users->find_actor(actor.id())!=&actor)
        throw std::logic_error("Save map or actor membership mismatch");
    const auto position=zone.users->position(actor.id());
    if (!position || !std::isfinite(position->x) || !std::isfinite(position->y) ||
        !std::isfinite(position->z))
        throw std::logic_error("Save position unavailable");
    return *position;
}
}
