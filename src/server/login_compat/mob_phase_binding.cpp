#include "mob_phase_binding.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
NativeMobZone::NativeMobZone(game::RuntimeZone& zone,NativeMobZoneInputs p)
    :zone_(zone),map_(zone.map),mobs_(zone.mobs.get()),users_(zone.users.get()),inputs_(std::move(p)){
    if(!inputs_.lifetime||!inputs_.assets||!inputs_.catalog||!inputs_.random||
       !inputs_.init||!inputs_.stack||!inputs_.ai||!inputs_.returns||!inputs_.combat||
       !inputs_.attacks||!inputs_.linked||!inputs_.traps||
       &inputs_.init->random!=inputs_.random.get())
        throw std::invalid_argument("Incomplete or foreign native mob zone providers");
    check(zone);
    if(!inputs_.attacks->matches(zone,*inputs_.assets,*inputs_.catalog,*inputs_.random,
                                  *inputs_.stack,*inputs_.ai,*inputs_.returns))
        throw std::logic_error("Mob idle and attack owners differ");
    idle_=std::make_unique<game::VerticalMobsNativeZoneIdle>(zone,*inputs_.random,
        *inputs_.stack,*inputs_.catalog,*inputs_.ai,*inputs_.returns);
}
void NativeMobZone::check(const game::RuntimeZone& zone)const{
    if(&zone!=&zone_||!map_||!mobs_||!users_||zone.map!=map_||
       zone.mobs.get()!=mobs_||zone.users.get()!=users_||!zone.linked_mobs||
       !zone.mob_population||map_->settings.id<0||map_->settings.id>65535||
       inputs_.assets->maps.find(static_cast<std::uint16_t>(map_->settings.id))!=map_)
        throw std::logic_error("Native mob phase lost actual zone or map");
}
game::PrimaryMobBindings NativeMobZone::idle_bindings(game::RuntimeZone& zone){
    check(zone);return {*inputs_.random,*idle_,*inputs_.init,*inputs_.linked};
}
void NativeMobZone::attack(game::RuntimeZone& zone,game::MobRuntime& mob,std::uint32_t tick){
    check(zone);
    if(mob.zone!=mobs_||!mob.cell||mobs_->find(mob.id)!=&mob||!mob.definition||
       inputs_.assets->mob_runtime.find(mob.definition->id)!=mob.definition||
       !inputs_.catalog->mob(mob.definition->id))
        throw std::logic_error("Native attack subject has foreign zone or definition");
    game::vertical_mobs_native_zone_attack(zone,mob,tick,*inputs_.random,*inputs_.stack,
        *inputs_.catalog,*inputs_.combat,*inputs_.ai,*inputs_.returns,*inputs_.attacks);
}
void NativeMobZone::traps(game::RuntimeZone& zone,std::uint32_t tick){
    check(zone);inputs_.traps(zone,tick);
}
NativeMobPhase::NativeMobPhase(Root::Strand strand,game::MobPool& pool,
    std::shared_ptr<game::MobInitPorts> init,std::shared_ptr<void> lifetime,Resolve resolve,Retain retain)
    :strand_(std::move(strand)),pool_(pool),init_(std::move(init)),lifetime_(std::move(lifetime)),
     resolve_(std::move(resolve)),retain_(std::move(retain)){
    if(!strand_.running_in_this_thread()||!init_||!lifetime_||!resolve_||!retain_||
       !pool_.has_applied_skills_runtime())
        throw std::invalid_argument("Incomplete native mob phase providers");
}
void NativeMobPhase::require_strand()const{
    if(!strand_.running_in_this_thread())throw std::logic_error("Mob phase outside world strand");
}
NativeMobZone& NativeMobPhase::resolve(game::RuntimeZone& zone){
    require_strand();auto& graph=resolve_(zone);
    if(!graph.uses_init(*init_))throw std::logic_error("Foreign mob init owner");
    return graph;
}
std::shared_ptr<void> NativeMobPhase::retain(game::MobRuntime& mob){
    require_strand();
    if(!pool_.is_prepared(mob)||!mob.zone||!mob.cell||mob.zone->find(mob.id)!=&mob||
       !mob.has_applied_skills())
        throw std::logic_error("Unprepared mob in native phase");
    auto* zone=mob.zone;const auto id=mob.id;auto token=retain_(mob);
    if(!token||!pool_.is_prepared(mob)||mob.zone!=zone||mob.id!=id||zone->find(id)!=&mob)
        throw std::logic_error("Mob phase retention lost its subject");
    return token;
}
game::PrimaryMobBindings NativeMobPhase::bindings(game::RuntimeZone& zone){
    return resolve(zone).idle_bindings(zone);
}
std::shared_ptr<void> NativeMobPhase::retain_idle_mob(game::MobRuntime& mob){return retain(mob);}
std::shared_ptr<void> NativeMobPhase::retain_attack_mob(game::MobRuntime& mob){return retain(mob);}
void NativeMobPhase::update_attack_mob(game::RuntimeZone& zone,game::MobRuntime& mob,std::uint32_t tick){
    require_strand();if(!pool_.is_prepared(mob))throw std::logic_error("Mob attack lost allocation");
    // Upstream active attack traversal already owns its retention token.
    resolve(zone).attack(zone,mob,tick);
}
void NativeMobPhase::update_traps(game::RuntimeZone& zone,std::uint32_t tick){resolve(zone).traps(zone,tick);}

namespace {
class Frame final:public game::PrimaryFramePrefixServices {
public:
    Frame(std::shared_ptr<game::PrimaryFramePrefixServices> base,std::shared_ptr<NativeMobPhase> mobs,RebirthFrame rebirth)
        :base_(std::move(base)),mobs_(std::move(mobs)),rebirth_(std::move(rebirth)){}
    std::shared_ptr<void> retain_packet_actor(game::Actor& a)override{return base_->retain_packet_actor(a);}
    void update_actor_packets(game::RuntimeZone& z,game::Actor& a)override{base_->update_actor_packets(z,a);}
    std::uint32_t packet_tick(game::RuntimeZone& z)override{return base_->packet_tick(z);}
    void update_actor_reset_position(game::RuntimeZone& z,game::Actor& a,std::uint32_t t)override{base_->update_actor_reset_position(z,a,t);}
    std::shared_ptr<void> retain_skill_actor(game::Actor& a)override{return base_->retain_skill_actor(a);}
    const game::ItemDefinitions& actor_items(game::Actor& a)override{return base_->actor_items(a);}
    void update_actor_recover(game::RuntimeZone& z,game::Actor& a,std::uint32_t t)override{base_->update_actor_recover(z,a,t);}
    void update_actor_pvp_timeout(game::RuntimeZone& z,game::Actor& a,std::uint32_t t)override{base_->update_actor_pvp_timeout(z,a,t);}
    void update_actor_rebirth(game::RuntimeZone& z,game::Actor& a,std::uint32_t t)override{rebirth_(z,a,t);}
    std::shared_ptr<void> retain_skill_mob(game::MobRuntime& m)override{return mobs_->retain_idle_mob(m);}
    void update_mob_recover(game::RuntimeZone& z,game::MobRuntime& m,std::uint32_t t)override{base_->update_mob_recover(z,m,t);}
    std::shared_ptr<void> retain_effect_actor(game::Actor& a)override{return base_->retain_effect_actor(a);}
    void keep_actor_skills(game::RuntimeZone& z,game::Actor& a,std::uint32_t t)override{base_->keep_actor_skills(z,a,t);}
    std::shared_ptr<void> retain_effect_mob(game::MobRuntime& m)override{return mobs_->retain_idle_mob(m);}
    std::shared_ptr<void> retain_effect_user(game::Actor& a)override{return base_->retain_effect_user(a);}
    void update_timeovers(game::RuntimeZone& z,game::Actor& a,std::uint32_t t)override{base_->update_timeovers(z,a,t);}
    game::PrimaryEffectAdminDeadlines effect_admin_deadlines(game::Actor& a)override{return base_->effect_admin_deadlines(a);}
    void update_admin_notice(game::RuntimeZone& z,game::Actor& a,std::uint32_t t)override{base_->update_admin_notice(z,a,t);}
    std::shared_ptr<void> retain_attack_mob(game::MobRuntime& m)override{return mobs_->retain_attack_mob(m);}
    void update_attack_mob(game::RuntimeZone& z,game::MobRuntime& m,std::uint32_t t)override{mobs_->update_attack_mob(z,m,t);}
private:
    std::shared_ptr<game::PrimaryFramePrefixServices> base_;std::shared_ptr<NativeMobPhase> mobs_;RebirthFrame rebirth_;
};
}
std::shared_ptr<game::PrimaryFramePrefixServices> bind_native_mob_frame(
    std::shared_ptr<game::PrimaryFramePrefixServices> base,std::shared_ptr<NativeMobPhase> mobs,RebirthFrame rebirth){
    if(!base||!mobs||!rebirth)throw std::invalid_argument("Missing native mob frame owners");
    return std::make_shared<Frame>(std::move(base),std::move(mobs),std::move(rebirth));
}
}
