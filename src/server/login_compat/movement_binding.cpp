#include "movement_binding.hpp"
#include "synchronous_route.hpp"
#include "eternity/game/vertical_world_inventory_pickup.hpp"
#include <stdexcept>
#include <set>
#include <utility>

namespace ep45::world {
namespace game = eternity::game;
using Ports = SessionOwner::Runtime::Ports;
using Disconnect = Ports::DisconnectService;

MoveGameplay::Other bind_inventory_dispatch(Root::Strand strand,
    std::weak_ptr<SessionOwner> owner,ResolveInventoryInputs resolve,MoveGameplay::Other other) {
    if(owner.expired()||!resolve||!other)
        throw std::invalid_argument("Incomplete live inventory dispatch");
    auto active=std::make_shared<std::set<MoveSession*>>();
    return [strand=std::move(strand),owner=std::move(owner),resolve=std::move(resolve),
            other=std::move(other),active](MoveSession& session,const eternity::net::Packet& packet) {
        if(!strand.running_in_this_thread())
            throw std::logic_error("Inventory dispatch outside world strand");
        if(packet.size()<2) throw std::invalid_argument("Malformed gameplay packet");
        if(packet[1]!=2||(packet[0]!=5&&packet[0]!=6)) {other(session,packet);return;}
        const bool pickup=packet[0]==5;
        if(packet.size()<(pickup?6U:5U))
            throw std::invalid_argument("Malformed inventory packet");
        auto world=owner.lock();
        auto pin=session.shared_from_this();
        auto* zone=session.admission().zone;
        if(!world||!zone||!session.world_user())
            throw std::logic_error("Inventory requires admitted session");
        auto& actor=session.world_user()->actor;
        auto validate=[&] {
            if(session.closing()||session.dispatch_failed()||!session.world_user()||
               &session.world_user()->actor!=&actor||session.admission().location!=4||
               session.admission().zone!=zone||!zone->users||!zone->items||
               zone->users->find_actor(actor.id())!=&actor||!actor.status().in_zone||
               actor.account_id()!=session.account_id()||
               world->registry().retain_actor(actor)!=pin||
               world->registry().find_account(session.account_id())!=pin)
                throw std::logic_error("Inventory lost exact retained actor or zone");
        };
        validate();
        if(!active->insert(&session).second)
            throw std::logic_error("Reentrant inventory request for session");
        struct Guard {
            std::set<MoveSession*>& active;MoveSession* session;
            ~Guard(){active.erase(session);}
        } guard{*active,&session};
        auto p=resolve(session,*zone);
        validate();
        if(!p.lifetime||p.zone!=zone||!p.assets||!p.pool||!p.actions||
           (pickup?!p.pickup:!p.drop))
            throw std::invalid_argument("Missing real inventory providers");
        if(!zone->map||zone->map->settings.id<0||zone->map->settings.id>65535||
           p.assets->maps.find(static_cast<std::uint16_t>(zone->map->settings.id))!=zone->map)
            throw std::logic_error("Inventory map belongs to foreign catalog");
        // Check after the original exchange/shop prefix and pickup setting
        // read, before the original handler reaches mutation. The provider
        // must retain item and zone ownership through synchronous callbacks.
        struct Actions final:game::VerticalInventoryActions {
            game::VerticalInventoryActions& inner;
            decltype(validate)& check;
            Actions(game::VerticalInventoryActions& a,decltype(validate)& c):inner(a),check(c){}
            void cancel_action_exchange(game::Actor& a) override {check();inner.cancel_action_exchange(a);check();}
            void end_shop(game::Actor& a) override {check();inner.end_shop(a);check();}
            bool pickup_checks() override {check();auto value=inner.pickup_checks();check();return value;}
        } actions(*p.actions,validate);
        if(pickup) {
            // Use the upstream complete retained pickup owner, not the lower
            // level quest-only wrapper: it pins the selected ground allocation,
            // fences admission teardown and applies 0701/0707/0603 through
            // the actual session save binding and its recursive cache mutex.
            auto save=world->runtime().save_binding(session);
            if(!save||!save->owns_session(session))
                throw std::logic_error("Pickup has no matching session save binding");
            auto quests=session.quests_lease();
            if(!quests||!quests->quests().owns_actor(actor))
                throw std::logic_error("Pickup requires installed live quest owner");
            using Pickup=game::VerticalWorldInventoryPickup<>;
            std::shared_ptr<const game::ItemQuestLinks> links(p.assets,&p.assets->item_quests);
            // The local actions wrapper retains the stronger dispatcher checks;
            // its alias is synchronous, and the pickup owner never escapes.
            auto guarded=std::shared_ptr<game::VerticalInventoryActions>(p.lifetime,&actions);
            auto live=Pickup::create(strand,world->registry(),pin,*zone,
                std::move(save),p.pickup,std::move(guarded),std::move(links),p.pool,
                [](MoveSession&,const eternity::net::Packet&) {
                    throw std::logic_error("Pickup owner received foreign opcode");
                });
            try {live->dispatch(session,packet);}
            catch(...) {live->stop();throw;}
            live->stop();
        } else {
            (void)game::vertical_inventory_guarded_drop_request(actor,packet,*p.drop,*p.pool,actions);
        }
        // The native handler already produced its original reply or ignore
        // outcome. No second dispatch, grant or synthetic response here.
    };
}

struct MovementBinding::State {
    decltype(Ports::configure_admission) configure_original, configure;
    Disconnect base, zone, disconnect;
    decltype(Ports::gameplay) gameplay;
    runtime::SynchronousRoute<Disconnect> route;
    std::shared_ptr<MoveWorld> world;
    std::shared_ptr<MoveComposition> composition;
    bool installed = false;

    void require_bound() const {
        if (!composition || !configure || !gameplay || !disconnect)
            throw std::logic_error("Movement providers not bound before admission");
    }
    void close(bool zone_path, MoveSession& session, std::optional<std::uint32_t> reason,
               std::function<void()> done) {
        require_bound();
        // The upstream movement disconnect decorator invokes its downstream
        // service synchronously, then closes the queue on the real completion.
        // Both base and in-zone save completion therefore share its fences.
        route.run(zone_path ? zone : base, [&] {
            disconnect(session, reason, std::move(done));
        });
    }
};

MovementBinding::MovementBinding() : state_(std::make_shared<State>()) {}

void MovementBinding::install(Ports& ports, SessionOwner::ZoneCompletion& zone_completion) {
    auto state = state_;
    if (state->installed || !ports.configure_admission || !ports.disconnect ||
        ports.gameplay || ports.disconnect_fence || !zone_completion)
        throw std::invalid_argument("Movement requires uninstalled runtime and real close providers");
    state->configure_original = std::move(ports.configure_admission);
    state->base = std::move(ports.disconnect);
    state->zone = std::move(zone_completion);
    ports.configure_admission = [state](MoveSession& session, game::WorldAdmissionUser& user,
                                         const game::PlayerSnapshot& snapshot) {
        state->require_bound(); state->configure(session, user, snapshot);
    };
    ports.gameplay = [state](MoveSession& session, game::RuntimeZone& zone) {
        state->require_bound(); return state->gameplay(session, zone);
    };
    ports.disconnect = [state](MoveSession& session, std::optional<std::uint32_t> reason,
                               std::function<void()> done) {
        state->close(false, session, reason, std::move(done));
    };
    zone_completion = [state](MoveSession& session, std::optional<std::uint32_t> reason,
                              std::function<void()> done) {
        state->close(true, session, reason, std::move(done));
    };
    state->installed = true;
}

void MovementBinding::bind(Root::Strand strand, const std::shared_ptr<SessionOwner>& owner,
                           game::WorldUsers& users, MovementInputs inputs) {
    auto state = state_;
    if (!strand.running_in_this_thread() || !owner || !state->installed || state->composition ||
        owner->registry().size() || !inputs.lifetime || !inputs.party || !inputs.duel ||
        !inputs.guild || !inputs.shop || !inputs.guild_refresh || !inputs.log_bytes ||
        !inputs.stack_bytes || !inputs.speeds || !inputs.inventory || !inputs.other)
        throw std::invalid_argument("Incomplete live movement providers");
    auto retained = std::make_shared<MovementInputs>(std::move(inputs));
    auto world = MoveWorld::create(retained,owner->registry(),users,*retained->party,
        retained->shop,*retained->duel,*retained->guild,retained->guild_refresh,
        retained->log_bytes,*retained->speeds,game::world_frame_tick_ms,retained->stack_bytes);
    auto inventory = bind_inventory_dispatch(strand,owner,retained->inventory,retained->other);
    auto composition = world->composition<MoveGameplay>(strand,std::move(inventory));
    Ports decorated{};
    decorated.configure_admission = [configure=state->configure_original](
        MoveSession& session, game::WorldAdmissionUser& user, const game::PlayerSnapshot& snapshot) {
        configure(session, user, snapshot);
        if (session.closing()) return;
        // The original projection uses -1 for a disconnected recipient.
        // WorldChannel owns the actual native socket, and its connection
        // identity is explicitly NOT a native descriptor. Only publish an
        // open sentinel after verifying the real connection is active.
        const auto& channel = session.channel();
        if (!channel.connection_identity || !channel.send)
            throw std::logic_error("Missing actual movement connection");
        const auto identity = channel.connection_identity();
        if (!identity || identity->generation.expired() || !identity->active || !identity->active())
            throw std::logic_error("Movement connection already closed");
        session.party_user().send_socket = 0;
    };
    std::weak_ptr<State> weak = state;
    decorated.disconnect = [weak](MoveSession& session, std::optional<std::uint32_t> reason,
                                   std::function<void()> done) {
        auto state = weak.lock();
        if (!state) throw std::logic_error("Movement disconnect owner released");
        auto actual = state->route.take();
        actual(session, reason, std::move(done));
    };
    composition->install(decorated);
    state->configure = std::move(decorated.configure_admission);
    state->gameplay = std::move(decorated.gameplay);
    state->disconnect = std::move(decorated.disconnect);
    state->world = std::move(world);
    state->composition = std::move(composition);
}
std::shared_ptr<MoveWorld> MovementBinding::world() const {
    state_->require_bound(); return state_->world;
}
std::shared_ptr<MoveComposition> MovementBinding::composition() const {
    state_->require_bound(); return state_->composition;
}
}
