#pragma once
#include "eternity/game/vertical_world_actor_scene.hpp"
#include "eternity/game/world_native_send_services.hpp"
#include <memory>

namespace ep45::world {
namespace game = eternity::game;
namespace net = eternity::net;

struct ActorSceneInputs {
    // The actual shared world send owner supplies recipient leases, shared
    // buffers, connection state and the existing per-session priority queues.
    std::shared_ptr<game::WorldNativeSendPorts> send;
    std::shared_ptr<game::PartyMembershipSendWorld> party;
    // Actual effect, combat, social and failure services. Only view broadcasts
    // are implemented by this adapter; other operations are delegated.
    std::shared_ptr<game::VerticalSceneServices> gameplay;
    std::shared_ptr<game::ActorEffectDatabase> database;
};

// Call on the session's world strand. This result retains its service
// providers but not the session itself (no ownership cycle). The world owner
// must drain all actor aliases before releasing the session's party projection.
game::VerticalWorldActorScene make_actor_scene(
    game::VerticalWorldSession::Strand strand,
    game::VerticalWorldSession& session,
    const game::PlayerSnapshot& snapshot, ActorSceneInputs inputs);

// Direct cell-view publication for zone objects and actors. The caller pins
// the actual zone and runs on the world strand through the complete send.
void send_zone_cell_view(game::RuntimeZone& zone, game::CellCoordinates center,
                         const net::Packet& packet, game::WorldNativeSendPorts& ports);
}
