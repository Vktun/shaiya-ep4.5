#include "rebirth_binding.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
game::Actor& actor_of(game::VerticalWorldSession& s){
    if(!s.world_user())throw std::logic_error("Soul requires selected actor");
    return s.world_user()->actor;
}
}
RetainedSoulWorld::RetainedSoulWorld(Root::Strand strand,std::weak_ptr<SessionOwner> owner,
    game::VerticalWorldSession& session,SoulInputs p)
    :strand_(std::move(strand)),owner_(std::move(owner)),session_(session),actor_(actor_of(session)),
     p_(std::move(p)),map_(actor_,session.zone_entry(),session.admission()){
    if(!p_.lifetime||!p_.player||!p_.assets||!p_.random||!p_.lifecycle||!p_.party||
       !p_.blessing_reduction||!p_.bind_scratch||!p_.ultimate_item_soul)
        throw std::invalid_argument("Incomplete real soul owners");
    check(actor_);
    if(!p_.lifecycle->uses_assets(*p_.assets)||&p_.lifecycle->player(actor_)!=p_.player.get())
        throw std::logic_error("Soul and death lifecycle owners differ");
}
bool RetainedSoulWorld::matches(game::VerticalWorldSession& s)const noexcept{
    return &s==&session_&&s.world_user()&&&s.world_user()->actor==&actor_&&p_.lifecycle->matches(s);
}
void RetainedSoulWorld::check(const game::Actor& a)const{
    if(!strand_.running_in_this_thread()||&a!=&actor_||!matches(session_)||
       session_.closing()||session_.dispatch_failed()||!session_.character()||
       a.account_id()!=session_.account_id()||!a.death_metadata_bound()||
       p_.player->user_id!=a.account_id()||p_.player->character.id!=a.id()||
       p_.player->character.level!=a.status().level)
        throw std::logic_error("Foreign soul actor or core");
    auto owner=owner_.lock();
    if(!owner||owner->registry().retain_actor(actor_).get()!=&session_||
       owner->registry().find_account(session_.account_id()).get()!=&session_)
        throw std::logic_error("Soul lost retained session");
}
std::shared_ptr<game::PartyRegistryParty> RetainedSoulWorld::retain_party(game::PartyNormalMembership& p){check(actor_);return p_.party->retain_party(p);}
game::VerticalCombatSoulLeader RetainedSoulWorld::retain_leader(game::PartyMembershipUser& m){check(actor_);return p_.party->retain_leader(m);}
game::PartyMembershipWorld& RetainedSoulWorld::membership_world(){check(actor_);return p_.party->membership_world();}
game::UserPosition RetainedSoulWorld::leader_position(const game::Actor& a){check(actor_);return p_.party->leader_position(a);}
void RetainedSoulWorld::drop_experience(game::Actor& a,std::int32_t penalty){
    check(a);
    auto owner=owner_.lock();if(!owner)throw std::logic_error("Soul save owner released");
    auto save=owner->runtime().save_binding(session_);
    if(!save||!save->owns_session(session_))throw std::logic_error("Soul has no actual save binding");
    auto& replica=session_.character()->replica();
    std::lock_guard lock(save->save_mutex());
    const auto before=replica.core();
    if(before.user_id!=a.account_id()||before.character.id!=a.id()||
       before.experience!=p_.player->experience||before.character.level!=a.status().level)
        throw std::logic_error("Experience loss core and replica differ");
    struct Delivery final:game::VerticalCombatExperienceDropServices {
        game::Actor& actor;game::PlayerCore& player;
        std::function<std::int32_t(const game::Actor&)>& reduction;
        std::function<void(const eternity::net::Packet&)> send;
        Delivery(game::Actor& a,game::PlayerCore& p,
            std::function<std::int32_t(const game::Actor&)>& r,
            std::function<void(const eternity::net::Packet&)> s)
            :actor(a),player(p),reduction(r),send(std::move(s)){}
        std::int32_t experience_drop_reduction(const game::Actor& a)override{
            if(&a!=&actor)throw std::logic_error("Foreign blessing subject");
            return reduction(a);
        }
        void send_experience_drop_database(game::Actor& a,const eternity::net::Packet& packet)override{
            if(&a!=&actor||packet.size()!=10||packet[0]!=2||packet[1]!=6)
                throw std::logic_error("Invalid original ExpDrop packet");
            auto dword=[&](unsigned offset){std::uint32_t v=0;for(unsigned i=0;i<4;++i)v|=std::uint32_t(packet[offset+i])<<(8*i);return v;};
            if(dword(2)!=a.account_id()||dword(6)!=player.experience)
                throw std::logic_error("ExpDrop packet identity mismatch");
            send(packet);
        }
    } delivery(a,*p_.player,p_.blessing_reduction,[&](const eternity::net::Packet& packet){
        if(save->apply(packet)!=game::InventoryReplicaResult::applied)
            throw std::logic_error("ExpDrop rejected by live save binding");
    });
    game::vertical_combat_experience_drop(a,*p_.player,p_.assets->experience,penalty,delivery);
    check(a);
    if(replica.core().experience!=p_.player->experience)
        throw std::logic_error("ExpDrop replica failed to publish");
}
game::MobTargetingLifecycleWorld& RetainedSoulWorld::rebirth_world(game::Actor& a){check(a);return *p_.lifecycle;}
std::pair<game::UserPosition,std::int32_t> RetainedSoulWorld::bind_scratch(const game::Actor& a){check(a);return p_.bind_scratch(a);}
game::UserPosition RetainedSoulWorld::actor_position(const game::Actor& a){check(a);return map_.position(a);}
void RetainedSoulWorld::bind_from_zone(game::Actor& a,game::UserPosition& out,std::int32_t& map){
    check(a);const auto& current=map_.zone_map(a);
    if(current.settings.id<0||current.settings.id>65535||
       p_.assets->maps.find(static_cast<std::uint16_t>(current.settings.id))!=&current)
        throw std::logic_error("Foreign soul zone map");
    (void)game::vertical_combat_zone_bind(current,p_.assets->maps.all(),
        a.appearance().identity.country,map_.position(a),out,map,*p_.random);
}
void RetainedSoulWorld::bind_from_map(game::Actor& a,std::uint16_t map,game::UserPosition& out){
    check(a);auto* configured=p_.assets->maps.find(map);
    if(!configured)throw std::logic_error("Missing original soul map");
    (void)game::vertical_combat_map_bind(configured->definition,a.appearance().identity.country,
        map_.position(a),out,*p_.random);
}
void RetainedSoulWorld::ultimate_item_soul(game::Actor& a){check(a);p_.ultimate_item_soul(a);}
namespace {
class Timeout final:public game::VerticalCombatRecoverySoloSoulServices {
public:
    Timeout(game::VerticalWorldSession& s,RebirthTimeoutInputs& p)
        :game::VerticalCombatRecoverySoloSoulServices(actor_of(s),s.party_user(),s.party_requests(),*p.soul),p_(p){}
    game::LoadedActor& loaded(game::Actor& a)override{return p_.recovery->loaded(a);}
    std::uint32_t& next_recovery(game::Actor& a)override{return p_.recovery->next_recovery(a);}
    std::shared_ptr<void> retain(game::Actor& a)override{return p_.recovery->retain(a);}
    void update_duel(game::Actor& a,std::uint32_t tick)override{p_.recovery->update_duel(a,tick);}
    const game::ItemDefinitions& effect_item_definitions(game::Actor&)override{return p_.soul->assets().items;}
    std::span<const std::byte> vehicle_item_record(const game::GroundItem& i)override{return p_.vehicle->vehicle_item_record(i);}
    std::array<std::uint8_t,101> rebirth_log_scratch(const game::Actor& a)override{return p_.log_scratch(a);}
    game::GameLogSubject rebirth_log_subject(const game::Actor& a)override{return p_.soul->lifecycle().subject(a);}
    std::chrono::sys_seconds rebirth_log_calendar()override{return p_.soul->lifecycle().local_calendar();}
    void send_rebirth_log(const eternity::net::Packet& bytes)override{p_.soul->lifecycle().send_game_log(bytes);}
private:RebirthTimeoutInputs& p_;
};
}
RebirthFrame bind_rebirth_timeout(Root::Strand strand,std::weak_ptr<SessionOwner> owner,ResolveRebirthTimeout resolve){
    if(owner.expired()||!resolve)throw std::invalid_argument("Missing actual rebirth timeout owner");
    return [strand=std::move(strand),owner=std::move(owner),resolve=std::move(resolve)]
        (game::RuntimeZone& zone,game::Actor& actor,std::uint32_t tick){
        if(!strand.running_in_this_thread())throw std::logic_error("Rebirth outside world strand");
        auto world=owner.lock();if(!world)throw std::logic_error("Rebirth lost registry");
        auto session=world->registry().retain_actor(actor);
        if(!session||session->closing()||session->dispatch_failed()||!session->world_user()||
           &session->world_user()->actor!=&actor||session->admission().zone!=&zone||
           session->admission().location!=4||!zone.users||zone.users->find_actor(actor.id())!=&actor||
           world->registry().find_account(session->account_id())!=session)
            throw std::logic_error("Rebirth lost actual actor membership");
        auto p=resolve(*session);
        if(!p.lifetime||!p.soul||!p.soul->matches(*session)||!p.recovery||!p.vehicle||!p.log_scratch)
            throw std::logic_error("Incomplete rebirth timeout dependencies");
        Timeout timeout(*session,p);
        session->begin_admission_pass();
        try{timeout.update_rebirth(actor,tick);}
        catch(...){session->end_admission_pass();throw;}
        session->end_admission_pass();
    };
}
}
