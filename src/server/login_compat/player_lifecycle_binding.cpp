#include "player_lifecycle_binding.hpp"
#include <cmath>
#include <exception>
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
game::Actor& checked_actor(const Root::Strand& strand,game::VerticalWorldSession& session){
    if(!strand.running_in_this_thread()||session.closing()||session.dispatch_failed()||
       !session.world_user()||!session.character())
        throw std::invalid_argument("Death lifecycle requires actual selected session");
    auto& actor=session.world_user()->actor;
    if(actor.account_id()!=session.account_id()||
       session.character()->pipeline().result().actor.get()!=&actor||
       !actor.death_metadata_bound())
        throw std::logic_error("Missing canonical Actor death metadata");
    return actor;
}
}
RetainedDeathLifecycle::RetainedDeathLifecycle(Root::Strand strand,
    game::VerticalWorldSession& session,std::shared_ptr<ZoneObjectPools> pools)
    :strand_(std::move(strand)),session_(session),actor_(checked_actor(strand_,session)),pools_(std::move(pools)){
    if(!pools_)throw std::invalid_argument("Missing world corpse owner");
}
bool RetainedDeathLifecycle::matches(game::VerticalWorldSession& session)const noexcept{
    return &session_==&session&&session.world_user()&&&session.world_user()->actor==&actor_;
}
void RetainedDeathLifecycle::require_actor(const game::Actor& actor)const{
    if(!strand_.running_in_this_thread()||&actor!=&actor_||!matches(session_)||
       actor.account_id()!=session_.account_id()||!actor.death_metadata_bound())
        throw std::logic_error("Foreign lifecycle Actor");
}
game::ActorDeathMetadata& RetainedDeathLifecycle::metadata(game::Actor& actor)noexcept{
    // Upstream Death reads these references inside noexcept projection reads.
    // A foreign or unbound Actor here is a broken owner invariant, not a
    // defaultable metadata value.
    try{require_actor(actor);return actor.death_metadata();}
    catch(...){std::terminate();}
}
std::int32_t& RetainedDeathLifecycle::death_penalty(game::Actor& a)noexcept{return metadata(a).penalty;}
std::uint32_t& RetainedDeathLifecycle::soul_state(game::Actor& a)noexcept{return metadata(a).soul;}
std::uint32_t& RetainedDeathLifecycle::rebirth_deadline(game::Actor& a)noexcept{return metadata(a).deadline;}
std::uint32_t& RetainedDeathLifecycle::rebirth_code(game::Actor& a)noexcept{return metadata(a).code;}
void RetainedDeathLifecycle::replace_resources(game::Actor& a,game::PlayerResources p){
    require_actor(a);a.replace_resources_raw(p);
}
void RetainedDeathLifecycle::reset_damage(game::Actor& a){require_actor(a);a.reset_damage_ledger();}
std::uint8_t RetainedDeathLifecycle::presentation_motion(const game::Actor& a)const{
    require_actor(a);return a.presentation_motion();
}
void RetainedDeathLifecycle::presentation_motion(game::Actor& a,std::uint8_t value){
    require_actor(a);a.presentation_motion(value);
}
void RetainedDeathLifecycle::enter_dead(game::Actor& a){
    require_actor(a);
    if(a.attack_state().mode!=1)throw std::logic_error("Corpse requires original dead state");
    // Original EnterDead has no zone operation for an absent zone.
    auto* zone=session_.admission().zone;
    if(!zone){
        if(a.status().in_zone)throw std::logic_error("Dead actor lost its actual zone");
        return;
    }
    if(session_.admission().location!=4||!zone->corpses||!zone->users||!zone->map||
       zone->users->find_actor(a.id())!=&a||!session_.zone_entry().bound||
       session_.zone_entry().character_id!=a.id())
        throw std::logic_error("Corpse requires actual zone membership");
    const auto position=zone->users->position(a.id());
    if(!position||!std::isfinite(position->x)||!std::isfinite(position->y)||!std::isfinite(position->z))
        throw std::logic_error("Corpse lost current position");
    if(pools_->corpse_index.find(a.id()))
        throw std::logic_error("Duplicate live corpse identity");
    // Original EnterDead captures live appearance, equipment and direction;
    // no extra appearance packet is sent here.
    auto* corpse=zone->corpses->create(a,*position,session_.zone_entry().direction);
    if(!corpse)return; // Original allocation failure, not synthetic corpse.
    if(!corpse->zone&&!corpse->cell){
        pools_->corpses.release(*corpse);
        throw std::logic_error("Corpse geometry rejected actual position");
    }
    if(corpse->zone!=zone->corpses.get()||pools_->corpse_index.find(a.id())!=corpse)
        throw std::logic_error("Foreign corpse index or zone owner");
}
std::optional<std::uint32_t> RetainedDeathLifecycle::find_dead(game::Actor& a,std::uint32_t id){
    require_actor(a);
    if(id!=a.id())throw std::logic_error("Foreign rebirth corpse ID");
    const auto* corpse=pools_->corpse_index.find(id);
    if(!corpse)return {};
    if(!corpse->zone||!corpse->cell||corpse->id!=id)
        throw std::logic_error("Invalid world corpse ownership");
    return id;
}
void RetainedDeathLifecycle::leave_dead(game::Actor& a,std::uint32_t id){
    require_actor(a);if(id!=a.id())throw std::logic_error("Foreign rebirth corpse ID");
    (void)pools_->corpse_index.leave(id); // Original ignores LeaveDead result.
}
void RetainedDeathLifecycle::send_recover_change(game::Actor& a,game::PlayerResources p){
    require_actor(a);a.send_recover_change(p);
}
void RetainedDeathLifecycle::rebirth(const game::UserPosition& position,std::int32_t kind,
    std::int32_t map,bool restore){
    require_actor(actor_);
    if(actor_.attack_state().mode!=1)return;
    if(session_.closing()||session_.dispatch_failed()||rebirthing_)
        throw std::logic_error("Invalid or reentrant rebirth request");
    auto pin=session_.shared_from_this();
    rebirthing_=true;
    struct Guard{bool& active;~Guard(){active=false;}} guard{rebirthing_};
    pin->begin_admission_pass();
    try{game::mob_targeting_rebirth(actor_,position,kind,map,restore,*this);}
    catch(...){pin->end_admission_pass();throw;}
    pin->end_admission_pass();
}
}
