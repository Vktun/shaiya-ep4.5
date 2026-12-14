#include "combat_runtime.hpp"
#include "eternity/game/vertical_combat_self_damage.hpp"
#include <type_traits>
#include <utility>

namespace ep45::world {
namespace {
// Do not accept an arbitrary slot in another catalog, even when its numeric
// ID/level matches. The actual mob owner still must have been constructed
// against this shared catalog; the pinned API has no accessor for that owner.
class Slots final:public game::VerticalCombatSkillSlotServices {
public:
    Slots(const SkillCombatInputs& a,game::VerticalCombatSkillSlotServices& inner)
        :zone_(a.zone),assets_(*a.assets),catalog_(*a.catalog),inner_(inner) {}
    std::optional<game::VerticalCombatSkillSlot> resolve(const game::MobRuntime& mob,
        const game::UserSkillDefinition& skill) override {
        if(mob.zone!=zone_.mobs.get()||zone_.mobs->find(mob.id)!=&mob||
           !mob.definition||assets_.mob_runtime.find(mob.type)!=mob.definition)
            throw std::logic_error("Foreign applied-skill mob");
        auto result=inner_.resolve(mob,skill);
        if(result&&(result->catalog!=&catalog_||result->slot>=catalog_.skill_slots()||
            catalog_.skill_definition(result->slot)!=&skill.effect))
            throw std::logic_error("Foreign applied-skill definition or slot");
        return result;
    }
private:
    game::RuntimeZone& zone_;
    const game::WorldAssets& assets_;
    const game::MobTargetingBindingCatalog& catalog_;
    game::VerticalCombatSkillSlotServices& inner_;
};
// Reuse the original multi-hit notification and scalar self-damage through
// the same live view and SkillDefinitions. Actual PvP damage/death and area
// target rules still require the caller's authoritative continuations.
class Strike final:public game::VerticalCombatUserSelfDamageWorld {
public:
    Strike(const SkillCombatInputs& a,SkillEffectPorts& p)
        :game::VerticalCombatUserSelfDamageWorld(a.view,a.assets->skills),
         actor_(a.runtime.actor()),zone_(a.zone),ports_(p) {}
    void hit(game::Actor& actor,game::Actor& target,const game::UserSkillDefinition& def,
             bool first,bool second) override {
        check(actor,&target);ports_.strike_hit(actor,target,def,first,second);
    }
    void self_death(game::Actor& actor,bool forced) override {
        check(actor,nullptr);ports_.strike_death(actor,forced);
    }
    void range(game::Actor& actor,game::Actor* target,const game::UserSkillDefinition& def) override {
        check(actor,target);ports_.strike_range(actor,target,def);
    }
    void range_select(game::Actor& actor,game::Actor* target,const game::UserSkillDefinition& def) override {
        check(actor,target);ports_.strike_range_select(actor,target,def);
    }
private:
    void check(const game::Actor& actor,const game::Actor* target) const {
        if(&actor!=&actor_||zone_.users->find_actor(actor.id())!=&actor||
           (target&&zone_.users->find_actor(target->id())!=target))
            throw std::logic_error("Foreign skill strike actor or target");
    }
    game::Actor& actor_;game::RuntimeZone& zone_;SkillEffectPorts& ports_;
};
static_assert(!std::is_abstract_v<Slots>);
static_assert(!std::is_abstract_v<Strike>);

class Actions final:public game::VerticalCombatItemOptionSkillServices {
public:
    Actions(const SkillCombatInputs& a,game::VerticalCombatSkillRuntimeDamage& damage,
            Slots& slots,Strike& strike,SkillEffectPorts& p)
        :game::VerticalCombatItemOptionSkillServices(*a.random,damage,a.targeting,a.assets->items,
             a.view,a.hits,slots,*p.group,*p.records,a.assets->mob_runtime,*a.catalog,
             strike,a.assets->skills,*p.stop),
         actor_(a.runtime.actor()),zone_(a.zone),ports_(p),clock_(*a.clock),sleep_(a.sleep_effects) {}
    void bind_options(game::VerticalCombatItemOptionWorld& options) {
        if(options_)throw std::logic_error("Skill options already bound");
        options_=&options;
    }
    game::VerticalCombatItemOptionWorld& item_option_world() override {
        if(!options_)throw std::logic_error("Missing retained item options");
        return *options_;
    }
    std::uint32_t tick_ms() override {return clock_.tick_ms();}
    game::MobAppliedSkillEffectServices& sleep_effect_services(game::MobRuntime& mob) override {
        require_mob(mob);return sleep_(mob);
    }
    void remaining_user_effect(game::UserSkillAction kind,game::Actor& actor,
        game::Actor* target,const game::UserSkillDefinition& def) override {
        require_actor(actor);if(target&&zone_.users->find_actor(target->id())!=target)
            throw std::logic_error("Foreign skill user target");
        ports_.remaining_user_effect(kind,actor,target,def);
    }
    void remaining_mob_effect(game::UserSkillAction kind,game::Actor& actor,
        game::MobRuntime* target,const game::UserSkillDefinition& def) override {
        require_actor(actor);if(target)require_mob(*target);
        ports_.remaining_mob_effect(kind,actor,target,def);
    }
    void self_death(game::Actor& actor) override {
        require_actor(actor);ports_.self_death(actor);
    }
private:
    void require_actor(const game::Actor& actor) const {
        if(&actor!=&actor_||zone_.users->find_actor(actor.id())!=&actor)
            throw std::logic_error("Foreign skill actor");
    }
    void require_mob(const game::MobRuntime& mob) const {
        if(mob.zone!=zone_.mobs.get()||zone_.mobs->find(mob.id)!=&mob)
            throw std::logic_error("Foreign skill mob");
    }
    game::Actor& actor_;
    game::RuntimeZone& zone_;
    SkillEffectPorts& ports_;
    game::VerticalCombatClock& clock_;
    std::function<game::MobAppliedSkillEffectServices&(game::MobRuntime&)> sleep_;
    game::VerticalCombatItemOptionWorld* options_=nullptr;
};
class Options final:public game::VerticalCombatItemOptionBoundWorld {
public:
    Options(game::Actor& actor,Actions& actions,SkillEffectPorts& p)
        :game::VerticalCombatItemOptionBoundWorld(actor,*p.option_guard,actions),ports_(p) {}
    std::span<const std::byte> jewel(std::uint8_t id) override {return ports_.jewel(id);}
    const game::UserSkillDefinition* mob_skill(std::uint8_t id) override {return ports_.mob_skill(id);}
private:
    SkillEffectPorts& ports_;
};
static_assert(!std::is_abstract_v<Actions>);
static_assert(!std::is_abstract_v<Options>);
struct Effects final {
    SkillEffectPorts ports;
    game::VerticalCombatSkillRuntimeDamage damage;
    Slots slots;
    Strike strike;
    Actions actions;
    Options options;
    Effects(const SkillCombatInputs& a,SkillEffectPorts p)
        :ports(std::move(p)),damage(a.runtime,*a.random,*a.zone.users,a.passive,*a.elements),
         slots(a,*ports.slots),strike(a,ports),actions(a,damage,slots,strike,ports),
         options(a.runtime.actor(),actions,ports) {
        actions.bind_options(options);
    }
};
}
SkillCombatOwners make_retained_skill_effects(const SkillCombatInputs& a,SkillEffectPorts p) {
    if(!a.assets||!a.catalog||!a.random||!a.elements||!a.clock||!a.inventory_pool||
       !a.zone.users||!a.zone.mobs||!a.sleep_effects||
       !p.lifetime||!p.slots||!p.group||!p.records||!p.stop||
       !p.strike_hit||!p.strike_range||!p.strike_range_select||!p.strike_death||
       !p.option_guard||!p.jewel||!p.mob_skill||!p.remaining_user_effect||
       !p.remaining_mob_effect||!p.self_death)
        throw std::invalid_argument("Incomplete real skill effect providers");
    auto graph=std::make_shared<Effects>(a,std::move(p));
    auto actions=std::shared_ptr<game::VerticalCombatViewSkillServices>(graph,&graph->actions);
    auto use=std::make_shared<RetainedSkillCastServices>(a,std::move(actions));
    auto options=std::shared_ptr<game::VerticalCombatItemOptionWorld>(graph,&graph->options);
    return {graph,std::move(use),std::move(options)};
}
}
