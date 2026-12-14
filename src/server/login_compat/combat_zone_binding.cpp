#include "combat_zone_binding.hpp"
#include "eternity/game/world_users.hpp"
#include "eternity/game/zone_users.hpp"
#include <stdexcept>

namespace ep45::world {
namespace {
struct AttackLease {
    // Reverse destruction order: scheduler, dependencies, session.
    std::shared_ptr<game::VerticalWorldSession> session;
    RetainedCombatWorld world;
    game::Actor* actor=nullptr;
};
class Bindings final:public game::VerticalCombatSchedulerZoneServices {
public:
    Bindings(SessionOwner& owner,game::RuntimeZone& zone,const ResolveCombatWorld& resolve)
        :owner_(owner),zone_(zone),resolve_(resolve){}
    std::shared_ptr<void> retain(game::Actor& actor) override {
        if(!active_.expired())throw std::logic_error("Reentered attack lease");
        auto session=owner_.registry().retain_actor(actor);
        if(!session||!session->world_user()||&session->world_user()->actor!=&actor||
           session->account_id()!=actor.account_id()||session->admission().zone!=&zone_||
           session->admission().location!=4||zone_.users->find_actor(actor.id())!=&actor)
            throw std::logic_error("Attack actor has no matching retained session and zone");
        auto world=resolve_(*session,zone_);
        if(!world.lifetime||!world.scheduler)
            throw std::logic_error("Missing actual combat scheduler or dependency lease");
        auto lease=std::make_shared<AttackLease>(AttackLease{std::move(session),std::move(world),&actor});
        active_=lease;
        return lease;
    }
    game::MobCombatSchedulerWorld& world(game::Actor& actor) override {
        auto lease=active_.lock();
        if(!lease||lease->actor!=&actor)
            throw std::logic_error("Combat scheduler lookup outside retained actor poll");
        return *lease->world.scheduler;
    }
private:
    SessionOwner& owner_;
    game::RuntimeZone& zone_;
    const ResolveCombatWorld& resolve_;
    std::weak_ptr<AttackLease> active_;
};
}
void poll_equipment_attack_zone(const Root::Strand& strand,
    const std::shared_ptr<SessionOwner>& owner,game::RuntimeZone& zone,
    std::uint32_t tick,const ResolveCombatWorld& resolve){
    if(!strand.running_in_this_thread()||!owner||!zone.users||!zone.mobs||!resolve)
        throw std::invalid_argument("Incomplete equipment-aware zone attack binding");
    // Pin this exact session owner through the synchronous upstream iteration.
    const auto retained=owner;
    Bindings bindings(*retained,zone,resolve);
    game::vertical_combat_scheduler_zone(*zone.users,tick,bindings);
}
}
