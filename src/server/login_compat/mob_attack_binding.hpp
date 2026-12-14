#pragma once
#include "combat_runtime.hpp"
#include "player_lifecycle_binding.hpp"
#include "eternity/game/vertical_mobs.hpp"
#include "eternity/game/mob_log.hpp"
#include "eternity/game/mob_targeting_lifecycle_ordinary.hpp"
#include <functional>
#include <memory>

namespace ep45::world {
// Per-hit real target services. Resolver must retain the selected Actor,
// scene, all actual combat/skill owners and log transports across callbacks.
// No separate damage ledger, shadow HP, or substitute death/reflect behavior.
struct NativeMobHitInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<game::ActorScene> scene;
    std::shared_ptr<game::VerticalMobsUserDamageLedger> ledger;
    std::shared_ptr<game::VerticalMobsBlockEffects> blocks;
    std::shared_ptr<game::VerticalMobsMirrorSkillDefinitions> mirror;
    std::shared_ptr<game::MobLogTransport> log;
    std::shared_ptr<game::ActorActionWorld> actions;
    std::shared_ptr<game::DuelWorld> duel;
    std::shared_ptr<game::UserPriorityAreaServices> priority;
    std::shared_ptr<RetainedDeathLifecycle> death;
    std::shared_ptr<game::VerticalCombatItemOptionWorld> options;
    std::function<void(game::Actor&)> stand;
    // Real CMob::Damage triple overload, not the entire death operation.
    std::function<bool(game::Actor&,game::MobRuntime&,std::array<std::int32_t,3>&,
                       const game::MobCombatCredit&)> reflect_damage;
    std::optional<std::string> original_mob_name;
};
// Per-cast original skill providers. The resolver pins the exact caster,
// target and paired zone, including the original log and heal state owners.
// Heal routing and attack coordination are supplied by pinned upstream code.
struct NativeMobSkillInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<game::VerticalMobsSkillAttackWorld> attack;
    std::shared_ptr<game::VerticalMobsPriorityHitTailWorld> views;
    std::shared_ptr<game::MobLogTransport> log;
    std::shared_ptr<game::VerticalMobsSkillHealWorld> heal;
    std::optional<std::string> original_mob_name;
    std::function<void(game::MobRuntime&,game::Actor&,const game::MobTargetingBindingSkill&)> debuff;
};
struct NativeMobAttackInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<const game::WorldAssets> assets;
    std::shared_ptr<const game::MobTargetingBindingCatalog> catalog;
    std::shared_ptr<game::MicrosoftRandom> random;
    std::shared_ptr<game::MobAiStateServices> stack;
    std::shared_ptr<game::VerticalMobsAiStateOwners> ai;
    std::shared_ptr<game::VerticalMobsReturnDependencies> returns;
    std::shared_ptr<const game::MobDeathExperience> death_rules;
    std::shared_ptr<MobRewardWorld> mob_death;
    // Only the remaining non-normal branch, never a second Attack/UseSkill.
    std::shared_ptr<game::VerticalMobsStationaryAttackWorld> other;
    std::function<NativeMobHitInputs(game::MobRuntime&,game::VerticalWorldSession&)> resolve;
    std::function<NativeMobSkillInputs(game::MobRuntime&,game::VerticalWorldSession&,const game::MobTargetingBindingSkill&)> resolve_skill;
};

class RetainedMobAttacks final:public game::VerticalMobsStationaryAttackWorld {
public:
    RetainedMobAttacks(Root::Strand,std::weak_ptr<SessionOwner>,game::RuntimeZone&,NativeMobAttackInputs);
    bool matches(const game::RuntimeZone&,const game::WorldAssets&,
        const game::MobTargetingBindingCatalog&,const game::MicrosoftRandom&,
        const game::MobAiStateServices&,const game::VerticalMobsAiStateOwners&,
        const game::VerticalMobsReturnDependencies&)const noexcept;
    void attack(game::MobRuntime&,std::uint32_t,game::Actor&) override;
    void use_skill(game::MobRuntime&,std::uint32_t,game::Actor&,const game::MobTargetingBindingSkill&) override;
    void other_attack(game::MobRuntime&,std::uint32_t,game::Actor&,std::size_t) override;
private:
    std::shared_ptr<game::VerticalWorldSession> retain(game::MobRuntime&,game::Actor&)const;
    Root::Strand strand_;
    std::weak_ptr<SessionOwner> owner_;
    game::RuntimeZone& zone_;
    NativeMobAttackInputs inputs_;
};
}
