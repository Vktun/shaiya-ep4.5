#pragma once
#include "eternity/game/vertical_world_session_owner.hpp"
#include "eternity/game/world_root.hpp"
#include <memory>

namespace ep45::world {
using SessionOwner = eternity::game::VerticalWorldSessionSqlOwner;
using Root = eternity::game::WorldRoot<eternity::game::VerticalWorldSession>;

class ZoneSelector;

// These providers must operate on the real retained world. No fallback services
// are installed here. Call and destroy on the shared world strand.
struct RootInputs {
    std::shared_ptr<eternity::game::ServerMaps> maps;
    // enqueue_wait must be empty; compose_root binds the actual root queue.
    eternity::game::MobZoneServicesInputs zones;
    std::unique_ptr<eternity::game::MobPool> mob_pool;
    eternity::game::MobPrimaryZoneTransport transport;
    eternity::game::VerticalWorldPorts ports;
    eternity::game::WorldFrameDriver::OverrunCounter overruns;
    Root::Update update;
    std::shared_ptr<ZoneSelector> selector;
    eternity::game::WorldFrameDriver::Failure failure;
};

std::shared_ptr<Root> compose_root(Root::Strand strand,
    const std::shared_ptr<SessionOwner>& owner, RootInputs inputs);

struct SelectionInputs {
    eternity::storage::SqlServerConfig database;
    std::uint8_t database_id = 1;
    std::shared_ptr<eternity::game::InventoryReplicaPool> inventory;
    std::shared_ptr<eternity::game::SkillReplicaPool> skills;
    std::shared_ptr<eternity::game::QuestReplicaPool> quests;
    std::shared_ptr<eternity::game::PointItemPool> points;
};

// Root must be running unless preparing a fresh offline endpoint.
// Do not start the prepared transport until root.start() succeeds. The caller
// retains root, owner, transport and both executors through shutdown. Creating
// a listener does not advertise a realm or call start().
std::shared_ptr<eternity::net::WorldServer> bind_live_transport(
    asio::io_context& socket_io, Root::Strand strand,
    const std::shared_ptr<Root>& root, const std::shared_ptr<SessionOwner>& owner,
    const std::shared_ptr<eternity::session::Registry>& network,
    eternity::net::WorldServerOptions options,
    eternity::net::LoadCharacters roster, eternity::net::DispatchCharacter commands,
    SelectionInputs selection, bool prepare_offline=false);
}
