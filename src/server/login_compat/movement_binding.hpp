#pragma once
#include "live_world_binding.hpp"
#include "eternity/game/vertical_move_shared_world.hpp"
#include "eternity/game/vertical_world_session_gameplay.hpp"
#include <memory>

namespace ep45::world {
using MoveSession = eternity::game::VerticalWorldSession;
using MoveGameplay = eternity::game::VerticalWorldSessionGameplay;
using MoveWorld = eternity::game::VerticalMoveSharedWorld<MoveSession>;
using MoveComposition = eternity::game::VerticalMoveRuntimeComposition<MoveGameplay,Root::Strand,MoveSession>;

struct MovementInputs {
    // Retains the actual dependencies (not SessionOwner or this binding).
    std::shared_ptr<void> lifetime;
    std::shared_ptr<eternity::game::PartyMembershipSendWorld> party;
    std::shared_ptr<eternity::game::DuelWorld> duel;
    std::shared_ptr<eternity::game::VerticalGuildDuelMovementServices> guild;
    MoveWorld::Shop shop;
    MoveWorld::GuildRefresh guild_refresh;
    MoveWorld::LogBytes log_bytes;
    MoveWorld::StackBytes stack_bytes;
    std::shared_ptr<const std::array<float,5>> speeds;
    MoveGameplay::Other other;
};

// Install the proxies before constructing SessionOwner. Bind the actual
// registry immediately afterwards, on the same world strand, before accepting
// any client. If using install_session_zone_services, pass the wrapped
// zone_completion to it; otherwise all cleanup must use the base disconnect.
class MovementBinding final {
public:
    MovementBinding();
    void install(SessionOwner::Runtime::Ports& ports, SessionOwner::ZoneCompletion& zone_completion);
    void bind(Root::Strand strand, const std::shared_ptr<SessionOwner>& owner,
              eternity::game::WorldUsers& users, MovementInputs inputs);
    std::shared_ptr<MoveWorld> world() const;
    std::shared_ptr<MoveComposition> composition() const;
private:
    struct State;
    std::shared_ptr<State> state_;
};
}
