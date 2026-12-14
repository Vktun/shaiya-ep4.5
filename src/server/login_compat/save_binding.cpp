#include "save_binding.hpp"
#include "recovery_path.hpp"
#include <cmath>
#include <algorithm>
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
void guarded_replica_bag_move(game::CharacterReplica& replica,std::recursive_mutex& save_mutex,
    std::uint32_t account,std::uint32_t character,std::span<const std::uint8_t> packet,
    BagMoveIdentity source,std::optional<BagMoveIdentity> destination) {
    // Original 0703: account DWORD, source bag/slot/count, target bag/slot/count.
    // The replica moves the source into target; occupied positions swap.
    if(packet.size()!=12||packet[0]!=3||packet[1]!=7||!account||!character||
       !source.uid||!source.count||(destination&&(!destination->uid||
       !destination->count||destination->uid==source.uid)))
        throw std::invalid_argument("Invalid whole-item move envelope or identity");
    std::uint32_t encoded=0;
    for(unsigned i=0;i<4;++i) encoded|=std::uint32_t(packet[2+i])<<(8*i);
    const auto sb=packet[6],ss=packet[7],db=packet[9],ds=packet[10];
    if(encoded!=account||sb>=6||db>=6||ss>=24||ds>=24||(sb==db&&ss==ds))
        throw std::invalid_argument("Foreign account or invalid DB inventory position");
    // Empty target ignores both count bytes in the original DB implementation.
    // An occupied target writes both counts before swapping. Limit this helper
    // to whole swaps; the distinct merge/deletion transaction needs its oracle.
    if(destination&&(packet[8]!=source.count||packet[11]!=destination->count))
        throw std::invalid_argument("Whole-item swap must preserve both counts");
    std::lock_guard lock(save_mutex);
    auto core=replica.core();
    if(core.user_id!=account||core.character.id!=character)
        throw std::logic_error("Foreign character replica");
    auto matches=[&](const auto& rows,std::uint8_t bag,std::uint8_t slot,
                     std::optional<BagMoveIdentity> expected) {
        const auto found=std::find_if(rows.begin(),rows.end(),[&](const auto& r){
            return r.item.bag==bag&&r.item.slot==slot;
        });
        if(!expected) return found==rows.end();
        return found!=rows.end()&&found->item.uid==expected->uid&&
            found->item.count==expected->count&&
            std::count_if(rows.begin(),rows.end(),[&](const auto& r){
                return r.item.uid==expected->uid;
            })==1;
    };
    const auto before=replica.inventory().inventory();
    if(!matches(before,sb,ss,source)||!matches(before,db,ds,destination))
        throw std::logic_error("Stale or duplicated item move source/destination");
    if(replica.apply(packet)!=game::InventoryReplicaResult::applied)
        throw std::logic_error("Original DB-agent move rejected");
    const auto after=replica.inventory().inventory();
    if(!matches(after,sb,ss,destination)||!matches(after,db,ds,source)||
       after.size()!=before.size())
        throw std::logic_error("DB-agent move result differs from expected whole swap");
    // The original cache sets dirty markers. The real save transaction owns
    // SQL commit and SaveSuccess; never clear them here or retry on failure.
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
