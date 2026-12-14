#include "mob_runtime_owner.hpp"
#include <atomic>
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
class DamageFactory final : public game::MobDamagePoolServices {
public:
    std::unique_ptr<game::MobDamageRecord> construct() override {
        return std::make_unique<game::MobDamageRecord>();
    }
};
class SkillFactory final : public game::MobAppliedSkillPoolServices {
public:
    std::unique_ptr<game::MobAppliedSkill> construct() override {
        return std::make_unique<game::MobAppliedSkill>();
    }
};
class Dependencies final : public game::MobPoolServices {
public:
    Dependencies(std::shared_ptr<const game::MobTargetingBindingCatalog> catalog,
                 std::uint32_t mob_seed, std::uint32_t skill_seed, MobRuntimePorts ports)
        : catalog_(std::move(catalog)), ports_(std::move(ports)),
          mob_ids(mob_seed), skill_ids_(skill_seed),
          damage_(damage_factory_), skills_(skill_factory_),
          runtime(*catalog_, skills_, skill_ids_, *ports_.skills) {}

    std::unique_ptr<game::MobRuntime> construct() override {
        return std::make_unique<game::MobRuntime>();
    }
    std::uint32_t unix_time() override { return ports_.unix_time(); }
    game::MobDamagePool& damage_pool() override { return damage_; }
    void release_compiled_ai(game::MobRuntime& mob) override { ports_.release_compiled_ai(mob); }
    void release_stack_ai(game::MobRuntime& mob) override { ports_.release_stack_ai(mob); }
    void close_lua(void* state) override { ports_.close_lua(state); }

    // Member order ensures the catalog, ports and factories outlive the
    // shared heaps and runtime binding.
    std::shared_ptr<const game::MobTargetingBindingCatalog> catalog_;
    MobRuntimePorts ports_;
    std::uint32_t mob_ids;
private:
    std::atomic<std::uint32_t> skill_ids_;
    DamageFactory damage_factory_;
    SkillFactory skill_factory_;
    game::MobDamagePool damage_;
    game::MobAppliedSkillPool skills_;
public:
    game::MobAppliedSkillsRuntime runtime;
};
}

MobRuntimeResources make_mob_runtime(
    std::shared_ptr<const game::MobTargetingBindingCatalog> catalog,
    std::uint32_t mob_seed, std::uint32_t skill_seed, MobRuntimePorts ports) {
    if (!catalog || !ports.lifetime || !ports.random || !ports.skills ||
        !ports.unix_time || !ports.tick || !ports.compiled_ai || !ports.lua_ai ||
        !ports.release_compiled_ai || !ports.release_stack_ai || !ports.close_lua)
        throw std::invalid_argument("Incomplete live mob runtime dependencies");
    auto owner = std::make_shared<Dependencies>(
        std::move(catalog), mob_seed, skill_seed, std::move(ports));
    MobRuntimeResources result;
    result.dependencies = owner;
    // Aliasing ownership is not enough for an independently allocated init
    // object; callbacks retain the owner and therefore the borrowed RNG.
    result.init = std::make_shared<game::MobInitPorts>(game::MobInitPorts{
        *owner->ports_.random,
        [owner] { return owner->ports_.tick(); },
        [owner](game::MobRuntime& mob, std::uint8_t ai) {
            return owner->ports_.compiled_ai(mob, ai);
        },
        [owner](game::MobRuntime& mob) { owner->ports_.lua_ai(mob); }
    });
    result.pool = std::make_unique<game::MobPool>(owner->mob_ids, *owner, owner->runtime);
    return result;
}
}
