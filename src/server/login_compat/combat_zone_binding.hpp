#pragma once
#include "live_world_binding.hpp"
#include "eternity/game/vertical_combat_scheduler_zone.hpp"
#include <functional>
#include <memory>

namespace ep45::world {
namespace game=eternity::game;

// The resolver returns the real per-session scheduler and a lease retaining
// all borrowed equipment, target, RNG, scene and damage/death dependencies.
// Resolving must be a pure ownership lookup, not an attack or state mutation.
struct RetainedCombatWorld {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<game::MobCombatSchedulerWorld> scheduler;
};
using ResolveCombatWorld=std::function<RetainedCombatWorld(game::VerticalWorldSession&,game::RuntimeZone&)>;

// One invocation of the existing equipment-aware zone pass, not another
// periodic scheduler. Caller must pin the actual zone (primary or instance)
// through the pass, supply the original frame tick and serialize on strand.
// Do not invoke alongside the legacy WorldRoot user-attack phase.
void poll_equipment_attack_zone(const Root::Strand&,
    const std::shared_ptr<SessionOwner>&,game::RuntimeZone&,
    std::uint32_t tick,const ResolveCombatWorld&);
}
