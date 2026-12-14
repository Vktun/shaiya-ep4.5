#include "mob_attack_binding.hpp"
#include "eternity/game/mob_targeting_actor.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
RetainedMobAttacks::RetainedMobAttacks(Root::Strand strand,std::weak_ptr<SessionOwner> owner,
    game::RuntimeZone& zone,NativeMobAttackInputs p)
    :strand_(std::move(strand)),owner_(std::move(owner)),zone_(zone),inputs_(std::move(p)){
    if(!strand_.running_in_this_thread()||owner_.expired()||!zone.map||!zone.mobs||!zone.users||
       !inputs_.lifetime||!inputs_.assets||!inputs_.catalog||!inputs_.random||!inputs_.stack||
       !inputs_.ai||!inputs_.returns||!inputs_.death_rules||!inputs_.mob_death||
       !inputs_.other||!inputs_.resolve||!inputs_.resolve_skill)
        throw std::invalid_argument("Incomplete real mob attack owners");
}
bool RetainedMobAttacks::matches(const game::RuntimeZone& zone,const game::WorldAssets& assets,
    const game::MobTargetingBindingCatalog& catalog,const game::MicrosoftRandom& random,
    const game::MobAiStateServices& stack,const game::VerticalMobsAiStateOwners& ai,
    const game::VerticalMobsReturnDependencies& returns)const noexcept{
    return &zone_==&zone&&inputs_.assets.get()==&assets&&inputs_.catalog.get()==&catalog&&
        inputs_.random.get()==&random&&inputs_.stack.get()==&stack&&inputs_.ai.get()==&ai&&
        inputs_.returns.get()==&returns;
}
std::shared_ptr<game::VerticalWorldSession> RetainedMobAttacks::retain(game::MobRuntime& mob,game::Actor& actor)const{
    if(!strand_.running_in_this_thread()||!zone_.map||!zone_.mobs||!zone_.users||
       mob.zone!=zone_.mobs.get()||!mob.cell||zone_.mobs->find(mob.id)!=&mob||
       !mob.definition||inputs_.assets->mob_runtime.find(mob.definition->id)!=mob.definition||
       !inputs_.catalog->mob(mob.definition->id)||zone_.users->find_actor(actor.id())!=&actor)
        throw std::logic_error("Foreign retained mob attack subject");
    auto root=owner_.lock();
    if(!root)throw std::logic_error("Mob attack lost session registry");
    auto session=root->registry().retain_actor(actor);
    if(!session||session->closing()||session->dispatch_failed()||!session->world_user()||
       &session->world_user()->actor!=&actor||session->admission().location!=4||
       session->admission().zone!=&zone_||actor.account_id()!=session->account_id()||
       !actor.status().in_zone||root->registry().find_account(session->account_id())!=session)
        throw std::logic_error("Mob attack lost exact target session");
    return session;
}
void RetainedMobAttacks::attack(game::MobRuntime& mob,std::uint32_t now,game::Actor& actor){
    auto session=retain(mob,actor);
    auto p=inputs_.resolve(mob,*session);
    if(retain(mob,actor)!=session||!p.lifetime||!p.scene||!p.ledger||!p.blocks||!p.mirror||
       !p.log||!p.actions||!p.duel||!p.priority||!p.death||!p.death->matches(*session)||!p.death->uses_assets(*inputs_.assets)||!p.options||
       !p.stand||!p.reflect_damage||!p.original_mob_name)
        throw std::logic_error("Incomplete actual mob hit owners");
    const auto map=zone_.map->settings.id;
    if(map<0||map>65535||inputs_.assets->maps.find(static_cast<std::uint16_t>(map))!=zone_.map)
        throw std::logic_error("Foreign mob attack map");
    // Required real target-specific services are bound to the same actor
    // and shared world owners for the lifetime of this synchronous hit.
    game::MobTargetingActorWorld target_world(*zone_.mobs,*zone_.users,*inputs_.random,*inputs_.stack);
    game::MobTargetingZone targeting(*zone_.mobs,*inputs_.catalog,target_world);
    game::VerticalMobsUserDamageSceneWorld user_damage(actor,*p.scene,*p.ledger);
    game::VerticalMobsOrdinaryUserDeath user_death(*inputs_.catalog,*p.death);
    game::VerticalMobsBoundDefenseOptions<game::VerticalCombatItemOptionWorld> options(*p.options);
    struct Stand {
        NativeMobHitInputs& p;
        void status_stand(game::Actor& actor){p.stand(actor);}
    } stand{p};
    struct Reflect {
        NativeMobHitInputs& p;
        bool damage(game::Actor& actor,game::MobRuntime& mob,std::array<std::int32_t,3>& values,
                    const game::MobCombatCredit& credit){return p.reflect_damage(actor,mob,values,credit);}
    } reflect{p};
    game::VerticalMobsLiveHitTailWorld<Stand,Reflect> tail(*zone_.mobs,*zone_.users,*p.priority,
        stand,reflect,inputs_.assets->skills,user_damage,*inputs_.catalog,targeting,*inputs_.ai,
        *inputs_.returns,user_death,options);
    const game::MobLogContext context{static_cast<std::uint16_t>(map),*p.original_mob_name};
    game::VerticalMobsNormalAttackComposition normal(*inputs_.catalog,*inputs_.random,*p.blocks,
        *p.mirror,context,*p.log,*p.actions,*p.duel,tail,*inputs_.death_rules,*inputs_.mob_death,*this);
    // Mob phase already pins the mob. This pass delays session finalization,
    // not zone/grid removal; providers must prohibit destructive reentry.
    session->begin_admission_pass();
    try{normal.attack(mob,now,actor);}
    catch(...){session->end_admission_pass();throw;}
    session->end_admission_pass();
}
void RetainedMobAttacks::use_skill(game::MobRuntime& mob,std::uint32_t now,game::Actor& actor,
    const game::MobTargetingBindingSkill& skill){
    auto session=retain(mob,actor);
    if(inputs_.catalog->skill(skill.id)!=&skill)
        throw std::logic_error("Foreign mob skill definition");
    auto p=inputs_.resolve_skill(mob,*session,skill);
    if(retain(mob,actor)!=session||inputs_.catalog->skill(skill.id)!=&skill||
       !p.lifetime||!p.attack||!p.views||!p.log||!p.heal||!p.original_mob_name||!p.debuff)
        throw std::logic_error("Incomplete retained mob skill owners");
    const auto map=zone_.map->settings.id;
    if(map<0||map>65535||inputs_.assets->maps.find(static_cast<std::uint16_t>(map))!=zone_.map)
        throw std::logic_error("Foreign mob skill map");
    const game::MobLogContext context{static_cast<std::uint16_t>(map),*p.original_mob_name};
    class Other final:public game::VerticalMobsBoundSkillHealEffects {
    public:
        Other(const game::MobTargetingBindingCatalog& catalog,const game::MobLogContext& context,
              NativeMobSkillInputs& p)
            :game::VerticalMobsBoundSkillHealEffects(catalog,*p.views,context,*p.log,*p.heal),ports_(p){}
        void debuff(game::MobRuntime& mob,game::Actor& actor,const game::MobTargetingBindingSkill& skill) override {
            ports_.debuff(mob,actor,skill);
        }
    private:
        NativeMobSkillInputs& ports_;
    } other(*inputs_.catalog,context,p);
    game::VerticalMobsBoundSkillEffects effects(*p.attack,*inputs_.death_rules,*inputs_.mob_death,other);
    // UseSkill owns its original effect dispatch. Do not replay its prefix
    // or alter the attack-slot cooldown written by the AI caller.
    session->begin_admission_pass();
    try{game::vertical_mobs_use_skill(mob,now,actor,skill,effects);}
    catch(...){session->end_admission_pass();throw;}
    session->end_admission_pass();
}
void RetainedMobAttacks::other_attack(game::MobRuntime& mob,std::uint32_t now,game::Actor& actor,std::size_t slot){
    auto session=retain(mob,actor);
    if(slot>=3)throw std::out_of_range("Invalid mob attack slot");
    session->begin_admission_pass();
    try{inputs_.other->other_attack(mob,now,actor,slot);}
    catch(...){session->end_admission_pass();throw;}
    session->end_admission_pass();
}
}
