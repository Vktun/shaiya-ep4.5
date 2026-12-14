#include "map_bootstrap.hpp"
#include "character_restore_check.hpp"
#include "eternity/game/world_assets.hpp"
#include "eternity/game/vertical_entry.hpp"
#include "eternity/storage/sql_server.hpp"
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {
namespace game = eternity::game;
namespace storage = eternity::storage;
namespace net = eternity::net;

std::uint32_t positive(std::string_view text, std::uint32_t max) {
    std::uint32_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
        value == 0 || value > max)
        throw std::invalid_argument("Invalid identity or database ID");
    return value;
}
struct Options {
    std::uint32_t uid, character;
    std::uint8_t server;
    std::filesystem::path map_ini;
};
Options parse(int argc, char** argv) {
    if (argc < 5 || argc > 6 || std::string_view(argv[1]) != "--disposable-sql-test")
        throw std::invalid_argument("Explicit disposable database test mode required");
    return {positive(argv[2], 2147483647), positive(argv[3], 2147483647),
            static_cast<std::uint8_t>(argc == 6 ? positive(argv[5], 255) : 1), argv[4]};
}

std::string account_name(storage::SqlServer& db, std::uint32_t uid) {
    const std::array<storage::Parameter, 1> args{static_cast<std::int64_t>(uid)};
    const auto result = db.query(
        "SELECT UserID FROM PS_UserData.dbo.Users_Master WHERE UserUID=?;", args);
    if (result.size() != 1 || result[0].rows.size() != 1 ||
        result[0].rows[0].size() != 1 || !result[0].rows[0][0])
        throw std::runtime_error("Game identity unavailable or ambiguous");
    auto name = *result[0].rows[0][0];
    if (name.empty() || name.size() > 12) throw std::runtime_error("Invalid game identity");
    return name;
}

net::Packet selection_packet(std::uint32_t id) {
    net::Packet request{4, 1};
    for (unsigned i = 0; i < 4; ++i)
        request.push_back(static_cast<std::uint8_t>(id >> (i * 8)));
    return request;
}

// The original procedures may write to the database. No success packet or live
// actor is created here. Use a disposable database even with rollback enabled.
void run(const Options& options) {
    const auto config = storage::SqlServerConfig::from_environment();
    if ((config.server != "127.0.0.1" && config.server != "localhost") ||
        config.database != "PS_GameDefs")
        throw std::runtime_error("Only local disposable SQL instances are allowed");
    const auto map_config = ep45::world::checked_map_configuration(options.map_ini);
    const auto maps = game::ServerMaps::load(map_config, options.map_ini.parent_path() / "Map");
    storage::SqlServer db(config);
    db.begin();
    try {
        const auto username = account_name(db, options.uid);
        const auto base = game::load_world_base(db);
        game::Characters characters(db, options.server, base);
        auto roster = characters.load(options.uid);
        game::Players players(db, options.server);
        game::PointItemStore products(db, options.server, "PS_GameData");
        game::InventoryReplicaPool inventory;
        std::optional<game::VerticalPersistenceSelection> selected;
        bool rejected = false;
        game::CharacterSelectionState state{options.uid, roster.country, true};
        const auto result = game::vertical_entry_select_persisted(
            state, selection_packet(options.character), roster, players, products,
            username, roster.max_grow, inventory,
            {[&](game::VerticalPersistenceSelection value) { selected.emplace(std::move(value)); },
             [&] { rejected = true; },
             [&](std::uint32_t) { rejected = true; }});
        if (result != game::CharacterSelectionResult::requested || state.enabled ||
            rejected || !selected || !selected->replica)
            throw std::runtime_error("Character selection rejected or incomplete");
        ep45::world::check_restored_character(*selected);
        const auto& snapshot = selected->snapshot;
        const auto& core = snapshot.core;
        if (core.user_id != options.uid || core.character.id != options.character)
            throw std::runtime_error("Loaded identity mismatch");
        const auto* map = maps.find(core.character.map);
        if (!map) throw std::runtime_error("Selected character has no configured map");
        if (core.character.level == 0 || core.character.level > 60)
            throw std::runtime_error("Persisted character outside EP4.5 level range");
        // Report, do not repair, the position. Original map normalization still
        // belongs to the real entry owner.
        const bool position_in_bounds = std::isfinite(core.x) && std::isfinite(core.y) &&
            std::isfinite(core.z) && map->definition.geometry().safe_position(core.x, core.z);
        // Preflight actual definition owners before live ActorLoadPipeline.
        // This is not actor creation: effect/scene/billing services still need
        // a real session. Do not invent them to make the check pass.
        const auto assets = game::WorldAssets::load(db, options.map_ini);
        for (const auto& item : snapshot.items)
            if (!assets->items.find(item.type,item.type_id))
                throw std::runtime_error("Missing original inventory item definition");
        for (const auto& skill : snapshot.skills)
            if (!assets->skills.find(skill.id,skill.level))
                throw std::runtime_error("Missing learned skill definition");
        const auto item_count = selected->replica->inventory().inventory().size();
        const auto bank_count = selected->replica->inventory().bank().size();
        const auto skill_count = snapshot.skills.size();
        const auto quest_count = snapshot.quests.size();
        const auto effect_count = snapshot.effects.size();
        const auto warning_count = snapshot.warnings.size();
        const auto catalog_count = snapshot.catalogs.size();
        const auto level = core.character.level;
        selected.reset();
        db.rollback();
        std::cout << "character_selection_loaded=1 replica_restored=1 raw_restore_verified=1 actor_definitions_checked=1 rollback_requested=1"
                  << " level=" << level
                  << " map_position_in_bounds=" << position_in_bounds
                  << " inventory=" << item_count << " bank=" << bank_count
                  << " skills=" << skill_count << " quests=" << quest_count
                  << " effects=" << effect_count << " catalogs=" << catalog_count
                  << " warnings=" << warning_count
                  << " (no live actor, map admission or gameplay)\n";
        if (warning_count != 0 || !position_in_bounds)
            throw std::runtime_error("Snapshot loaded with unresolved diagnostics");
    } catch (...) {
        if (db.transaction_active()) {
            try { db.rollback(); }
            catch (...) { std::cerr << "Rollback failed; inspect disposable SQL instance.\n"; }
        }
        throw;
    }
}
}
int main(int argc, char** argv) {
    std::optional<Options> options;
    try { options = parse(argc, argv); }
    catch (const std::invalid_argument&) {
        std::cerr << "Usage: ep45-character-check --disposable-sql-test <UserUID> <CharID> <Map.ini> [database-id]\n";
        return 2;
    }
    try { run(*options); return 0; }
    catch (...) {
        std::cerr << "Character check failed; inspect test identity, SQL contracts and map resources locally.\n";
        return 1;
    }
}
