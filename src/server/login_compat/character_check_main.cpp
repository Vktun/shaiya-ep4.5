#include "map_bootstrap.hpp"
#include "character_restore_check.hpp"
#include "eternity/game/world_assets.hpp"
#include "eternity/game/vertical_entry.hpp"
#include "eternity/game/vertical_session_character.hpp"
#include "eternity/game/item_pool.hpp"
#include <set>
#include <tuple>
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
    bool actor_fixture;
};
Options parse(int argc, char** argv) {
    if (argc < 5 || argc > 6 || (std::string_view(argv[1]) != "--disposable-sql-test" &&
         std::string_view(argv[1]) != "--disposable-actor-test"))
        throw std::invalid_argument("Explicit disposable database test mode required");
    return {positive(argv[2], 2147483647), positive(argv[3], 2147483647),
            static_cast<std::uint8_t>(argc == 6 ? positive(argv[5], 255) : 1), argv[4],
            std::string_view(argv[1]) == "--disposable-actor-test"};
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

void require(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}

// Check *resolved* inventory identities and content, retaining multiplicity.
// Craft and definition ID may be normalized later by the actual Actor loader.
auto item_key(const game::PlayerItem& i) {
    return std::make_tuple(i.uid,i.type,i.type_id,i.bag,i.slot,i.count,i.quality,i.gems);
}
using ItemKey=decltype(item_key(std::declval<const game::PlayerItem&>()));
std::multiset<ItemKey> item_keys(const std::vector<game::PlayerItem>& items) {
    std::multiset<ItemKey> result;
    std::set<std::uint64_t> uids;
    for(const auto& i:items) {
        require(i.uid && uids.insert(i.uid).second,"Missing or duplicate inventory UID");
        require(!i.relocated,"Inventory required original duplicate-slot repair");
        result.insert(item_key(i));
    }
    return result;
}
// Deliberately limited to an offline, neutral-benefit initialization fixture.
// Never substitute this scene for production: no zone, party, effect DB
// delivery or combat backend. Unexpected live work makes the test fail.
class OfflineScene final : public game::ActorScene, public game::ActorEffectDatabase {
public:
    unsigned forbidden=0,self_packets=0;
    void send_self(const net::Packet&) noexcept override {++self_packets;}
    void send_nearby(const net::Packet&) override {++forbidden;}
    void send_cell_view(const net::Packet&) override {++forbidden;}
    std::optional<bool> party_kind() const noexcept override {return std::nullopt;}
    void send_party(const net::Packet&) noexcept override {++forbidden;}
    void reset_damage() override {++forbidden;}
    std::optional<std::uint32_t> allocate_effect_id() noexcept override {++forbidden;return std::nullopt;}
    void release_effect_id(std::uint32_t) noexcept override {++forbidden;}
    std::uint32_t tick_ms() const noexcept override {return 1000;}
    void stop_target_mob(std::uint32_t) override {++forbidden;}
    void taunt(std::uint16_t,float) override {++forbidden;}
    game::ZoneUsers* user_zone() override {return nullptr;}
    game::UserShapeSocial user_shape_social() override {return {};}
    void finish_periodic_damage(game::EffectStatus&,const game::SkillDefinition&,
                               const game::EffectSource&,std::uint32_t) override {++forbidden;}
    void send_effect_database(const net::Packet&) noexcept override {++forbidden;}
};
void verify_actor(game::VerticalPersistenceSelection selection,const std::shared_ptr<game::WorldAssets>& assets,
                  std::uint8_t country) {
    const auto& p=selection.snapshot;
    require(p.effects.empty() && p.core.guild_id==0 && country<=1,
            "Actor fixture requires no persisted effects, no guild, and selected country");
    require(p.warnings.empty(),"Actor fixture cannot ignore load warnings");
    game::GroundItemPool pool;
    OfflineScene scene;
    game::ActorLoadOptions load;
    load.tick_ms=scene.tick_ms();load.country=country;load.inventory_pool=&pool;
    // Explicit fixture policy: disconnected_seconds=0, billing_type=0,
    // no blessing. This is not evidence of a live billing/blessing state.
    {
        game::VerticalSessionCharacter owner(std::move(selection),assets->actor_rules,load,scene);
        auto& pipeline=owner.pipeline();
        const auto& loaded=pipeline.result();
        require(loaded.actor && !loaded.learned.invalid,"Actor or learned definition missing");
        require(loaded.quests.invalid_active.empty() &&
                loaded.quests.active.size()==owner.snapshot().quests.size() &&
                loaded.quests.finished.size()==owner.snapshot().finished_quests.size(),
                "Quest definition restoration incomplete");
        pipeline.equipment();pipeline.passive();pipeline.effects();pipeline.billing();
        auto& actor=*loaded.actor;
        const auto& snapshot=owner.snapshot();
        require(actor.id()==snapshot.core.character.id &&
                actor.account_id()==snapshot.core.user_id &&
                actor.money()==snapshot.core.money &&
                actor.status().level==snapshot.core.character.level &&
                actor.appearance().identity.name==snapshot.core.character.name &&
                actor.appearance().identity.country==country &&
                !actor.status().in_zone,"Actor identity, money or admission state differs");
        require(item_keys(actor.inventory())==item_keys(snapshot.items),"Actor inventory differs");
        for(const auto& item:snapshot.items) {
            const auto retained=actor.retained_inventory_item(item.bag,item.slot);
            const auto* definition=assets->items.find(item.type,item.type_id);
            require(retained && retained->item && retained->pool==&pool &&
                    pool.is_allocated(*retained->item) && definition &&
                    retained->item->definition==definition &&
                    retained->item->item.uid==item.uid,"Actor item ownership differs");
            if(item.bag==0 && item.slot<13)
                require(actor.equipment_database_quality()[item.slot]==item.quality,
                        "Equipped database quality differs");
        }
        const auto maximum=actor.status().skills.equipment.base.maximum;
        const auto current=actor.resources();
        require(maximum.hp && current.hp<=maximum.hp && current.mp<=maximum.mp &&
                current.sp<=maximum.sp,"Invalid final resource bounds");
        const auto quick=owner.quick_slots().rows();
        require(quick.size()==snapshot.quick_slots.size(),"Quick slots count differs");
        for(std::size_t i=0;i<quick.size();++i) {
            const auto& a=quick[i];const auto& b=snapshot.quick_slots[i];
            require(std::tie(a.bar,a.slot,a.bag,a.number)==std::tie(b.bar,b.slot,b.bag,b.number),
                    "Quick slot differs");
        }
        require(scene.forbidden==0,"Actor initialization requested unsupported live scene work");
    }
    const auto stats=pool.statistics();
    require(stats.owned==stats.available && scene.forbidden==0,
            "Actor destruction retained inventory or requested live work");
    std::cout<<"actor_fixture=passed equipment/passive/effects/billing initialized"
             <<" self_packets_observed="<<scene.self_packets
             <<" (neutral benefits; no zone, no persisted effects or live packet delivery)\n";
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
        if (warning_count != 0 || !position_in_bounds)
            throw std::runtime_error("Snapshot loaded with unresolved diagnostics");
        if (options.actor_fixture) verify_actor(std::move(*selected),assets,roster.country);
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
        std::cerr << "Usage: ep45-character-check --disposable-sql-test|--disposable-actor-test <UserUID> <CharID> <Map.ini> [database-id]\n";
        return 2;
    }
    try { run(*options); return 0; }
    catch (...) {
        std::cerr << "Character check failed; inspect test identity, SQL contracts and map resources locally.\n";
        return 1;
    }
}
