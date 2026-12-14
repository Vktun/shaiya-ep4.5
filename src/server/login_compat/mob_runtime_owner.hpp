#pragma once
#include "eternity/game/mob_pool.hpp"
#include "eternity/game/mob_applied_skills_runtime.hpp"
#include <functional>
#include <memory>

namespace ep45::world {
namespace game = eternity::game;

// Actual external owners, not optional fallback handlers. The retained
// backend must keep every returned catalog port and AI resource valid until
// the final MobRuntime destructor. Cleanup must be safe on recycled mobs.
struct MobRuntimePorts {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<game::RandomSource> random;
    std::shared_ptr<game::MobAppliedSkillsRuntimeServices> skills;
    std::function<std::uint32_t()> unix_time;
    std::function<std::uint32_t()> tick;
    std::function<bool(game::MobRuntime&, std::uint8_t)> compiled_ai;
    std::function<void(game::MobRuntime&)> lua_ai;
    std::function<void(game::MobRuntime&)> release_compiled_ai;
    std::function<void(game::MobRuntime&)> release_stack_ai;
    std::function<void(void*)> close_lua;
};

struct MobRuntimeResources {
    // Destroy pool before the borrowed owners. Pass dependencies and init
    // to ZoneInputs before transferring pool into compose_root.
    std::shared_ptr<void> dependencies;
    std::shared_ptr<game::MobInitPorts> init;
    std::unique_ptr<game::MobPool> pool;
    MobRuntimeResources() = default;
    MobRuntimeResources(MobRuntimeResources&&) noexcept = default;
    MobRuntimeResources& operator=(MobRuntimeResources&&) = delete;
    MobRuntimeResources(const MobRuntimeResources&) = delete;
    MobRuntimeResources& operator=(const MobRuntimeResources&) = delete;
};

// Explicit seeds come from the real object-manager bootstrap; no guessed
// original counter values. Catalog remains stable until every mob is gone.
MobRuntimeResources make_mob_runtime(
    std::shared_ptr<const game::MobTargetingBindingCatalog> catalog,
    std::uint32_t mob_id_seed, std::uint32_t skill_id_seed, MobRuntimePorts ports);
}
