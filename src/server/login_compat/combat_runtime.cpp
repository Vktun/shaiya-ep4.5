#include "combat_runtime.hpp"
#include "eternity/game/world_users.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace ep45::world {
namespace {
void validate(const Root::Strand& strand,game::VerticalWorldSession& session,
              game::RuntimeZone& zone,const CombatRuntimeInputs& p){
    if(!strand.running_in_this_thread()||!session.world_user()||
       session.admission().location!=4||session.admission().zone!=&zone||
       !zone.map||!zone.users||!zone.mobs)
        throw std::invalid_argument("Combat requires its retained live session and zone");
    auto& actor=session.world_user()->actor;
    if(actor.account_id()!=session.account_id()||session.party_user().id!=actor.id()||
       zone.users->find_actor(actor.id())!=&actor||!actor.status().in_zone)
        throw std::logic_error("Combat actor ownership mismatch");
    if(!p.lifetime||!p.assets||!p.catalog||!p.random||!p.elements||!p.range_factors||
       !p.death_rules||!p.death||!p.fsm||!p.clock||!p.targeting||!p.priority||
       !p.skills||!p.inventory_pool||!p.actions||!p.sleep_effects||!p.log_damage||!p.enable_skill_user||
       !p.attack_user||!p.bind_skills)
        throw std::invalid_argument("Incomplete real combat providers");
    if(&p.skills->actor()!=&actor||zone.map->settings.id<0||zone.map->settings.id>65535||
       p.assets->maps.find(static_cast<std::uint16_t>(zone.map->settings.id))!=zone.map)
        throw std::logic_error("Foreign skill runtime or map catalog");
    auto finite=[](float x){return std::isfinite(x);};
    if(!std::all_of(p.elements->begin(),p.elements->end(),finite)||
       !std::all_of(p.range_factors->begin(),p.range_factors->end(),finite))
        throw std::invalid_argument("Nonfinite original combat constants");
}
class Hits final:public game::VerticalCombatAggroExServices {
public:
    Hits(game::Actor& actor,game::PartyMembershipUser& party,game::RuntimeZone& zone,
         const CombatRuntimeInputs& p)
        :game::VerticalCombatAggroExServices(actor,party,*p.death_rules,*p.death,
             *p.fsm,*p.clock,*zone.mobs,*zone.users),zone_(zone),p_(p){}
    std::span<const std::byte> mob_definition_record(const game::MobRuntime& mob) override {
        if(mob.zone!=zone_.mobs.get()||!mob.definition||
           p_.assets->mob_runtime.find(mob.definition->id)!=mob.definition)
            throw std::logic_error("Combat mob has foreign zone or template");
        const auto* record=p_.catalog->mob(mob.definition->id);
        if(!record||record->id!=mob.definition->id)
            throw std::logic_error("Missing retained mob definition record");
        return record->record;
    }
    void log_damage(game::MobRuntime& mob,std::uint32_t amount) override {
        (void)mob_definition_record(mob);p_.log_damage(mob,amount);
    }
private:
    game::RuntimeZone& zone_;
    const CombatRuntimeInputs& p_;
};
class Normal final:public game::VerticalCombatItemOptionNormalWorld {
public:
    Normal(game::RuntimeZone& zone,game::VerticalCombatRangedPassive& passive,
           game::MobTargetingZone& targeting,game::VerticalCombatView& view,
           Hits& hits,game::VerticalCombatItemOptionWorld& options,const CombatRuntimeInputs& p)
        :game::VerticalCombatItemOptionNormalWorld(*p.random,*zone.users,passive,*p.elements,
             targeting,p.assets->items,view,hits,options),hits_(hits),p_(p){}
    game::MobAppliedSkillEffectServices& sleep_effect_services(game::MobRuntime& mob) override {
        (void)hits_.mob_definition_record(mob);return p_.sleep_effects(mob);
    }
private:
    Hits& hits_;const CombatRuntimeInputs& p_;
};
class Scheduler final:public game::VerticalCombatTargetSchedulerWorld {
public:
    Scheduler(game::RuntimeZone& zone,game::UserSkillRuntime& skills,
              game::UserSkillUseServices& use,Normal& normal,game::VerticalCombatRange& range,
              const CombatRuntimeInputs& p)
        :game::VerticalCombatTargetSchedulerWorld(skills,use,normal,range,*zone.users,*zone.mobs,
             p.assets->mob_runtime,*p.catalog),zone_(zone),actor_(skills.actor()),p_(p){}
    game::Actor* enable_skill_user(game::Actor& actor,std::uint32_t id,std::uint16_t kind) override {
        require_actor(actor);
        // The complete original skill target eligibility is a required live
        // provider; it is not equivalent to a same-zone ID lookup.
        return p_.enable_skill_user(actor,id,kind);
    }
    std::int32_t map_team_mode(const game::Actor& actor) const override {
        require_actor(actor);return zone_.map->settings.war_type;
    }
    void attack_user(game::Actor& actor,game::Actor& target) override {
        require_actor(actor);
        if(zone_.users->find_actor(target.id())!=&target)
            throw std::logic_error("PvP target lost retained zone membership");
        p_.attack_user(actor,target);
    }
    game::Actor* find_user(game::Actor& actor,std::uint32_t id) override {
        require_actor(actor);return p_.actions->find_user(actor,id);
    }
    void send_move_cancel(game::Actor& actor,const eternity::net::Packet& packet) override {
        require_actor(actor);p_.actions->send_move_cancel(actor,packet);
    }
private:
    void require_actor(const game::Actor& actor)const{
        if(&actor!=&actor_)throw std::logic_error("Foreign combat actor");
    }
    game::RuntimeZone& zone_;game::Actor& actor_;const CombatRuntimeInputs& p_;
};
static_assert(!std::is_abstract_v<Hits>);
static_assert(!std::is_abstract_v<Normal>);
static_assert(!std::is_abstract_v<Scheduler>);
static_assert(!std::is_abstract_v<RetainedSkillCastServices>);

SkillCombatOwners checked_skills(const CombatRuntimeInputs& p,const SkillCombatInputs& args){
    auto owners=make_retained_skill_effects(args,p.bind_skills(args));
    if(!owners.lifetime||!owners.use||!owners.item_options)
        throw std::logic_error("Missing actual skill and item-option owners");
    if(!owners.use->matches_graph(args))
        throw std::logic_error("Foreign skill eligibility owners");
    return owners;
}
struct Graph final {
    // Destruction order is critical: scheduler and normal attack first,
    // then skill adapters, hit/range/view, shared providers and session.
    std::shared_ptr<game::VerticalWorldSession> session;
    CombatRuntimeInputs ports;
    game::Actor& actor;
    game::VerticalCombatActorRangedPassive passive;
    game::MobTargetingZone targeting;
    Hits hits;
    game::VerticalCombatRange range;
    game::VerticalCombatView view;
    SkillCombatOwners skills;
    Normal normal;
    Scheduler scheduler;
    Graph(game::VerticalWorldSession& s,game::RuntimeZone& zone,CombatRuntimeInputs p)
        :session(s.shared_from_this()),ports(std::move(p)),actor(s.world_user()->actor),
         passive(actor),targeting(*zone.mobs,*ports.catalog,*ports.targeting),
         hits(actor,s.party_user(),zone,ports),
         range(actor,*zone.users,s.motion(),*ports.range_factors,hits),
         view(actor,*zone.users,zone.map->definition.geometry().cell_count(),
              zone.map->definition.geometry().cell_count(),*ports.priority),
         skills(checked_skills(ports,{s,zone,*ports.skills,hits,range,view,targeting,passive,ports.assets,ports.inventory_pool,ports.catalog,ports.random,ports.elements,ports.clock,ports.sleep_effects})),
         normal(zone,passive,targeting,view,hits,*skills.item_options,ports),
         scheduler(zone,*ports.skills,*skills.use,normal,range,ports){}
};
}
RetainedCombatWorld make_combat_runtime(const Root::Strand& strand,
    game::VerticalWorldSession& session,game::RuntimeZone& zone,CombatRuntimeInputs inputs){
    validate(strand,session,zone,inputs);
    auto graph=std::make_shared<Graph>(session,zone,std::move(inputs));
    std::shared_ptr<game::MobCombatSchedulerWorld> scheduler(graph,&graph->scheduler);
    return {graph,std::move(scheduler)};
}
ResolveCombatWorld make_combat_resolver(Root::Strand strand,ResolveCombatInputs resolve){
    if(!resolve)throw std::invalid_argument("Missing actual combat input resolver");
    return [strand=std::move(strand),resolve=std::move(resolve)](
        game::VerticalWorldSession& session,game::RuntimeZone& zone){
        if(!strand.running_in_this_thread())throw std::logic_error("Combat resolver outside world strand");
        return make_combat_runtime(strand,session,zone,resolve(session,zone));
    };
}
}
