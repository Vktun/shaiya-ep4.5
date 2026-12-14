#pragma once
#include "eternity/game/mob_zone_services.hpp"
#include "eternity/game/item_pool.hpp"
#include "eternity/game/world_assets.hpp"
#include <functional>
#include <memory>

namespace ep45::world {
namespace game = eternity::game;
namespace net = eternity::net;

// One set of actual pools per world. Retain the same owner through all zone,
// actor and item cleanup; never allocate separate pools for individual zones.
struct ZoneObjectPools final {
    game::NpcPool npcs;
    game::CorpsePool corpses;
    game::WorldCorpses corpse_index;
    game::GroundItemPool items;
    explicit ZoneObjectPools(std::uint32_t item_serial = 1) : items(item_serial) {}
};

// Real scene and ID providers, supplied by the serialized world owner.
// A null NPC broadcast buffer has the existing reference drop semantics.
// All callbacks must retain the current zone and their actual service owners.
struct ZoneObjectPorts {
    std::function<std::uint32_t()> npc_id;
    std::function<std::uint32_t()> tick;
    std::function<void(game::RuntimeZone&, game::CellCoordinates, const net::Packet&)> cell_send;
    std::function<std::unique_ptr<game::NpcBroadcast>(game::RuntimeZone&, const net::Packet&,
                                                    std::optional<std::uint8_t>)> npc_broadcast;
    std::function<void(game::RuntimeZone&, const game::MapNpc&)> invalid_guard;
    std::function<void(game::RuntimeZone&, game::CorpseIssue, std::uint32_t)> corpse_diagnostic;
    std::function<std::shared_ptr<game::ZoneMobServices>(game::RuntimeZone&)> mob_services;
};

game::MobZoneServicesPorts bind_zone_objects(game::RuntimeZone& zone,
    std::shared_ptr<ZoneObjectPools> pools, ZoneObjectPorts ports);

struct ZoneInputs {
    std::shared_ptr<game::WorldAssets> assets;
    std::shared_ptr<ZoneObjectPools> pools;
    // Retains the actual MobPoolServices, applied-skill runtime, RNG and AI
    // services borrowed by the external MobPool and the init ports.
    std::shared_ptr<void> mob_dependencies;
    std::shared_ptr<game::MobInitPorts> mob_init;
    ZoneObjectPorts objects;
    std::function<std::uint32_t()> unix_time;
    std::function<game::ZoneLocalTime()> local_time;
};

// The returned inputs borrow the exact pool transferred into WorldRoot.
// Only compose_root completes enqueue_wait before creating MobZoneServices.
// The caller retains it until composition and must drain zones before release.
game::MobZoneServicesInputs make_zone_inputs(game::MobPool& pool, ZoneInputs inputs);
}
