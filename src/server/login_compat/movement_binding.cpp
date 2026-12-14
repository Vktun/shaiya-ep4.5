#include "movement_binding.hpp"
#include "synchronous_route.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace game = eternity::game;
using Ports = SessionOwner::Runtime::Ports;
using Disconnect = Ports::DisconnectService;

struct MovementBinding::State {
    decltype(Ports::configure_admission) configure_original, configure;
    Disconnect base, zone, disconnect;
    decltype(Ports::gameplay) gameplay;
    runtime::SynchronousRoute<Disconnect> route;
    std::shared_ptr<MoveWorld> world;
    std::shared_ptr<MoveComposition> composition;
    bool installed = false;

    void require_bound() const {
        if (!composition || !configure || !gameplay || !disconnect)
            throw std::logic_error("Movement providers not bound before admission");
    }
    void close(bool zone_path, MoveSession& session, std::optional<std::uint32_t> reason,
               std::function<void()> done) {
        require_bound();
        // The upstream movement disconnect decorator invokes its downstream
        // service synchronously, then closes the queue on the real completion.
        // Both base and in-zone save completion therefore share its fences.
        route.run(zone_path ? zone : base, [&] {
            disconnect(session, reason, std::move(done));
        });
    }
};

MovementBinding::MovementBinding() : state_(std::make_shared<State>()) {}

void MovementBinding::install(Ports& ports, SessionOwner::ZoneCompletion& zone_completion) {
    auto state = state_;
    if (state->installed || !ports.configure_admission || !ports.disconnect ||
        ports.gameplay || ports.disconnect_fence || !zone_completion)
        throw std::invalid_argument("Movement requires uninstalled runtime and real close providers");
    state->configure_original = std::move(ports.configure_admission);
    state->base = std::move(ports.disconnect);
    state->zone = std::move(zone_completion);
    ports.configure_admission = [state](MoveSession& session, game::WorldAdmissionUser& user,
                                         const game::PlayerSnapshot& snapshot) {
        state->require_bound(); state->configure(session, user, snapshot);
    };
    ports.gameplay = [state](MoveSession& session, game::RuntimeZone& zone) {
        state->require_bound(); return state->gameplay(session, zone);
    };
    ports.disconnect = [state](MoveSession& session, std::optional<std::uint32_t> reason,
                               std::function<void()> done) {
        state->close(false, session, reason, std::move(done));
    };
    zone_completion = [state](MoveSession& session, std::optional<std::uint32_t> reason,
                              std::function<void()> done) {
        state->close(true, session, reason, std::move(done));
    };
    state->installed = true;
}

void MovementBinding::bind(Root::Strand strand, const std::shared_ptr<SessionOwner>& owner,
                           game::WorldUsers& users, MovementInputs inputs) {
    auto state = state_;
    if (!strand.running_in_this_thread() || !owner || !state->installed || state->composition ||
        owner->registry().size() || !inputs.lifetime || !inputs.party || !inputs.duel ||
        !inputs.guild || !inputs.shop || !inputs.guild_refresh || !inputs.log_bytes ||
        !inputs.stack_bytes || !inputs.speeds || !inputs.other)
        throw std::invalid_argument("Incomplete live movement providers");
    auto retained = std::make_shared<MovementInputs>(std::move(inputs));
    auto world = MoveWorld::create(retained,owner->registry(),users,*retained->party,
        retained->shop,*retained->duel,*retained->guild,retained->guild_refresh,
        retained->log_bytes,*retained->speeds,game::world_frame_tick_ms,retained->stack_bytes);
    auto composition = world->composition<MoveGameplay>(strand,retained->other);
    Ports decorated{};
    decorated.configure_admission = [configure=state->configure_original](
        MoveSession& session, game::WorldAdmissionUser& user, const game::PlayerSnapshot& snapshot) {
        configure(session, user, snapshot);
        if (session.closing()) return;
        // The original projection uses -1 for a disconnected recipient.
        // WorldChannel owns the actual native socket, and its connection
        // identity is explicitly NOT a native descriptor. Only publish an
        // open sentinel after verifying the real connection is active.
        const auto& channel = session.channel();
        if (!channel.connection_identity || !channel.send)
            throw std::logic_error("Missing actual movement connection");
        const auto identity = channel.connection_identity();
        if (!identity || identity->generation.expired() || !identity->active || !identity->active())
            throw std::logic_error("Movement connection already closed");
        session.party_user().send_socket = 0;
    };
    std::weak_ptr<State> weak = state;
    decorated.disconnect = [weak](MoveSession& session, std::optional<std::uint32_t> reason,
                                   std::function<void()> done) {
        auto state = weak.lock();
        if (!state) throw std::logic_error("Movement disconnect owner released");
        auto actual = state->route.take();
        actual(session, reason, std::move(done));
    };
    composition->install(decorated);
    state->configure = std::move(decorated.configure_admission);
    state->gameplay = std::move(decorated.gameplay);
    state->disconnect = std::move(decorated.disconnect);
    state->world = std::move(world);
    state->composition = std::move(composition);
}
std::shared_ptr<MoveWorld> MovementBinding::world() const {
    state_->require_bound(); return state_->world;
}
std::shared_ptr<MoveComposition> MovementBinding::composition() const {
    state_->require_bound(); return state_->composition;
}
}
