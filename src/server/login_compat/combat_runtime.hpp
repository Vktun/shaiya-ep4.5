#pragma once
#include "combat_zone_binding.hpp"
#include "eternity/game/vertical_combat_retarget.hpp"
#include "eternity/game/vertical_combat_item_option_bound.hpp"
#include "eternity/game/vertical_combat_scheduler_target.hpp"
#include "eternity/game/vertical_combat_ranged_passive.hpp"
#include "eternity/game/world_assets.hpp"
#include "eternity/game/user_priority_area.hpp"
#include "eternity/game/vertical_world_session.hpp"
#include <stdexcept>
#include <utility>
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

// The real death-user projection and its mutable player core must come from
// the same retained live owner. Never use the immutable login snapshot.
struct MobRewardUser {
    std::shared_ptr<game::VerticalWorldSession> session;
    game::MobDeathUser* projection=nullptr;
    std::shared_ptr<game::PlayerCore> core;
    std::shared_ptr<game::ExperienceAwardPorts> experience_ports;
    std::function<game::ExperienceAwardOptions()> experience_options;
};

// Partial concrete death services: the remaining abstract methods are the
// actual death broadcast, party lock/range, loot, obelisk, log and effect
// owners. Upstream mob_death retains sole reward ordering and calculations.
// Resolver only acquires leases; it must not dispatch gameplay or substitute
// a different projection with the same ID. Retain the mob, party and session
// character through the full synchronous death pass; no destructive reentry.
class MobRewardWorld : public game::MobDeathWorld {
public:
    using Resolve=std::function<MobRewardUser(game::MobDeathUser&)>;
    MobRewardWorld(Root::Strand strand,
                   std::shared_ptr<game::VerticalWorldSession::Registry> registry,
                   std::shared_ptr<const game::StatusRules> statuses,
                   std::shared_ptr<const game::Experience> curve,
                   std::shared_ptr<const game::MobQuestLinks> quests,
                   Resolve resolve)
        :strand_(std::move(strand)),registry_(std::move(registry)),
         statuses_(std::move(statuses)),curve_(std::move(curve)),
         quests_(std::move(quests)),resolve_(std::move(resolve)) {
        if(!registry_||!statuses_||!curve_||!quests_||!resolve_)
            throw std::invalid_argument("Incomplete live mob reward dependencies");
    }

    void add_experience(game::MobDeathUser& user,std::uint32_t source,
                        std::int32_t amount) final {
        auto binding=resolve_user(user);
        auto& actor=binding.session->world_user()->actor;
        if(!binding.core||!binding.experience_ports||!binding.experience_options)
            throw std::logic_error("Missing live experience owner");
        auto check_core=[&] {
            if(binding.core->character.id!=actor.id()||
               binding.core->user_id!=actor.account_id())
                throw std::logic_error("Foreign mob reward player core");
        };
        check_core();
        if(binding.core->character.level!=user.level)
            throw std::logic_error("Stale mob reward level projection");
        auto options=binding.experience_options();
        options.skip_modifiers=false;
        validate_user(user,binding);
        check_core();
        if(binding.core->character.level!=user.level)
            throw std::logic_error("Mob reward level changed during option lookup");
        actor.gain_experience(*binding.core,*statuses_,*curve_,source,amount,
                              options,*binding.experience_ports);
        // The mutable core, not a parallel experience counter, is authoritative.
        validate_user(user,binding);
        check_core();
        user.level=binding.core->character.level;
    }

    void quest_kill(game::MobDeathUser& user,game::MobRuntime& mob) final {
        auto binding=resolve_user(user);
        auto& actor=binding.session->world_user()->actor;
        auto quests=binding.session->quests_lease();
        if(!quests||!quests->quests().owns_actor(actor))
            throw std::logic_error("Missing matching live mob quest session");
        // Reuse the original QuestUpdateKillMOB adapter including its DB and
        // client transport. Do not increment a second quest counter.
        quests->quests().kill_mob(mob.type,*quests_);
    }

private:
    MobRewardUser resolve_user(game::MobDeathUser& user) {
        if(!strand_.running_in_this_thread())
            throw std::logic_error("Mob reward outside world strand");
        auto binding=resolve_(user);
        validate_user(user,binding);
        return binding;
    }
    void validate_user(game::MobDeathUser& user,const MobRewardUser& binding) const {
        auto& session=binding.session;
        if(binding.projection!=&user||!session||session->closing()||
           session->dispatch_failed()||!session->world_user()||
           session->admission().location!=4||!session->admission().zone)
            throw std::logic_error("Mob reward lost live session");
        auto& actor=session->world_user()->actor;
        const auto* zone=session->admission().zone;
        if(!zone->users||zone->users->find_actor(actor.id())!=&actor||
           actor.id()!=user.id||actor.account_id()!=session->account_id()||
           !actor.status().in_zone||session->party_user().id!=user.id||
           session->party_requests().country!=user.country||
           registry_->retain_actor(actor)!=session||
           registry_->find_account(session->account_id())!=session)
            throw std::logic_error("Mob reward user ownership mismatch");
    }

    Root::Strand strand_;
    std::shared_ptr<game::VerticalWorldSession::Registry> registry_;
    std::shared_ptr<const game::StatusRules> statuses_;
    std::shared_ptr<const game::Experience> curve_;
    std::shared_ptr<const game::MobQuestLinks> quests_;
    Resolve resolve_;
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
    std::shared_ptr<MobRewardWorld> death;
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
