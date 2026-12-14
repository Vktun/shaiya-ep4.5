#pragma once
#include "combat_zone_binding.hpp"
#include "eternity/game/vertical_combat_retarget.hpp"
#include "eternity/game/vertical_combat_item_option_bound.hpp"
#include "eternity/game/vertical_combat_scheduler_target.hpp"
#include "eternity/game/vertical_combat_ranged_passive.hpp"
#include "eternity/game/world_assets.hpp"
#include "eternity/game/user_priority_area.hpp"
#include <array>
#include <functional>
#include <memory>

namespace ep45::world {

// Factories bind the existing learned-skill runtime and item-option guard.
// They borrow this poll's actual hit/range/view services, not copied combat
// state. Neither construction nor the lookup may execute gameplay.
struct SkillCombatInputs {
    game::VerticalWorldSession& session;
    game::RuntimeZone& zone;
    game::UserSkillRuntime& runtime;
    game::VerticalCombatHitServices& hits;
    game::VerticalCombatRange& range;
    game::VerticalCombatView& view;
    game::MobTargetingZone& targeting;
    game::VerticalCombatRangedPassive& passive;
};
struct SkillCombatOwners {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<game::UserSkillUseServices> use;
    std::shared_ptr<game::VerticalCombatItemOptionWorld> item_options;
};

// Borrow the actual world/session dependencies. No fallback RNG, default
// element matrix, damage ledger, skill catalog, death/drop or PvP services.
// The caller retains the actual zone and all target/party owners through each
// synchronous poll, and must supply the same original shared catalogs.
struct CombatRuntimeInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<const game::WorldAssets> assets;
    std::shared_ptr<const game::MobTargetingBindingCatalog> catalog;
    std::shared_ptr<game::RandomSource> random;
    std::shared_ptr<const std::array<float,81>> elements;
    std::shared_ptr<const std::array<float,5>> range_factors;
    std::shared_ptr<const game::MobDeathExperience> death_rules;
    std::shared_ptr<game::MobDeathWorld> death;
    std::shared_ptr<game::MobAiStateServices> fsm;
    std::shared_ptr<game::VerticalCombatClock> clock;
    std::shared_ptr<game::MobTargetingZoneWorld> targeting;
    std::shared_ptr<game::UserPriorityAreaServices> priority;
    std::shared_ptr<game::UserSkillRuntime> skills;
    std::shared_ptr<game::ActorActionWorld> actions;
    std::function<game::MobAppliedSkillEffectServices&(game::MobRuntime&)> sleep_effects;
    std::function<void(game::MobRuntime&,std::uint32_t)> log_damage;
    std::function<game::Actor*(game::Actor&,std::uint32_t,std::uint16_t)> enable_skill_user;
    std::function<void(game::Actor&,game::Actor&)> attack_user;
    std::function<SkillCombatOwners(const SkillCombatInputs&)> bind_skills;
};

// Construct a transient graph for the current session and zone. The returned
// alias retains every adapter until the complete equipment-aware poll returns.
// Do not cache across map transfer, logout or replacement.
RetainedCombatWorld make_combat_runtime(const Root::Strand&,
    game::VerticalWorldSession&,game::RuntimeZone&,CombatRuntimeInputs);
using ResolveCombatInputs=std::function<CombatRuntimeInputs(game::VerticalWorldSession&,game::RuntimeZone&)>;
ResolveCombatWorld make_combat_resolver(Root::Strand,ResolveCombatInputs);
}
