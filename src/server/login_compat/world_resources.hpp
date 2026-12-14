#pragma once
#include "combat_runtime.hpp"
#include "zone_object_services.hpp"
#include "map_bootstrap.hpp"
#include "eternity/game/creation.hpp"

namespace ep45::world {
// Explicit original allocation maxima and manager seeds, supplied by the
// authorized deployment. No guessing from row counts or default ID streams.
struct WorldResourceOptions {
    std::filesystem::path map_ini;
    std::uint16_t mob_max_id=0,mob_skill_max_id=0;
    std::uint8_t item_server_id=0;
    std::uint32_t item_start_id=0,item_object_serial=0,random_seed=0;
};
class WorldResources final {
public:
    static std::shared_ptr<WorldResources> load(const eternity::storage::SqlServerConfig&,
        const WorldResourceOptions&,std::shared_ptr<game::ItemIdClock>,std::ostream&);
    // Aliases retain the actual world owners; no independent pools or catalog
    // reload per zone, user or drop. The root must drain before destruction.
    std::shared_ptr<game::WorldAssets> assets;
    std::shared_ptr<game::ServerMaps> maps;
    std::shared_ptr<const game::MobTargetingBindingCatalog> targeting;
    std::shared_ptr<const MobLootTables> drops;
    std::shared_ptr<MobLootCatalogOwner> loot;
    std::shared_ptr<ZoneObjectPools> objects;
    std::shared_ptr<game::GroundItemPool> items;
    std::shared_ptr<game::MicrosoftRandom> random;
    std::shared_ptr<game::ItemIds> ids;
    std::shared_ptr<const game::CreationRules> creation;
    std::uint8_t item_server_id=0;
    SelectionInputs selection(eternity::storage::SqlServerConfig,std::uint8_t database_id) const;
private:
    WorldResources()=default;
    std::shared_ptr<game::InventoryReplicaPool> inventory_;
    std::shared_ptr<game::SkillReplicaPool> skills_;
    std::shared_ptr<game::QuestReplicaPool> quests_;
    std::shared_ptr<game::PointItemPool> points_;
};
// Offline check uses the native clock, not a test or per-drop ID generator.
std::shared_ptr<game::ItemIdClock> make_world_item_clock();
}
