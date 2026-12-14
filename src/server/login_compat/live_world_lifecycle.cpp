#include "live_world_lifecycle.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace net=eternity::net;
namespace auth=eternity::auth;
using Endpoint=runtime::TransportDrain::Endpoint;
using State=runtime::TransportDrain::State;

void start_live_endpoint(asio::io_context& socket_io,Root::Strand strand,
    const std::shared_ptr<Root>& root,const std::shared_ptr<SessionOwner>& owner,
    const std::shared_ptr<eternity::session::Registry>& network,
    const std::shared_ptr<auth::RealmDirectory>& realms,net::WorldServerOptions options,
    net::LoadCharacters roster,net::DispatchCharacter commands,
    SelectionInputs selection,std::shared_ptr<net::WorldServer>& transport){
    if(!strand.running_in_this_thread()||!root||!owner||!network||!realms||transport||
       !roster||!commands||!selection.database_id||!selection.inventory||
       !selection.skills||!selection.quests||!selection.points)
        throw std::invalid_argument("Incomplete live endpoint dependencies");
    const auto configured=realms->snapshot();
    if(configured.size()!=1||configured.front().id!=options.realm||configured.front().status!=2||
       options.address!="127.0.0.1"||options.realm>=254||
       (selection.database.server!="localhost"&&selection.database.server!="127.0.0.1"))
        throw std::logic_error("Live endpoint requires an offline isolated realm");
    if(&root->admission()!=&owner->world()||!owner->registry().matches_network_binding(network,options.realm)||
       owner->registry().admission_closed()||root->world_send_running())
        throw std::logic_error("Live root owner mismatch or already started");
    // Bind the listener before activating world timers and zones. No accepts
    // run until transport.start(). Retain the real transport on partial start.
    transport=bind_live_transport(socket_io,strand,root,owner,network,std::move(options),
        std::move(roster),std::move(commands),std::move(selection),true);
    if(!root->start())throw std::runtime_error("Real WorldRoot startup did not complete");
    transport->start();
    // start() posts socket work, not a verified online handshake. The realm
    // remains offline; publication requires a separate actual readiness gate.
}

LiveWorldShutdown::LiveWorldShutdown(Root::Strand strand,const std::shared_ptr<Root>& root,
    const std::shared_ptr<SessionOwner>& owner,std::shared_ptr<net::LoginServer> login,
    std::shared_ptr<net::WorldServer> world,std::shared_ptr<auth::RealmDirectory> realms,
    LiveShutdownInputs inputs)
    :strand_(std::move(strand)),owner_(owner),root_(root),login_(std::move(login)),
     world_(std::move(world)),realms_(std::move(realms)),inputs_(std::move(inputs)), sockets_(static_cast<bool>(login_),static_cast<bool>(world_)){
    require_strand();
    if(!root_||!owner_||!realms_||!inputs_.external_producers_fenced||
       !inputs_.socket_quiescent||inputs_.trackers.empty())
        throw std::invalid_argument("Incomplete live shutdown dependencies");
    for(const auto& tracker:inputs_.trackers)
        if(!tracker)throw std::invalid_argument("Missing live DB tracker");
    if(&root_->admission()!=&owner_->world()||
       (world_&&(!owner_->registry().matches_network_binding(world_->network_registry(),world_->realm())||
       world_->owner_identity()!=owner_->registry().owner_identity())))
        throw std::logic_error("Live shutdown owner mismatch");
}
void LiveWorldShutdown::require_strand()const{
    if(!strand_.running_in_this_thread())throw std::logic_error("Live lifecycle requires its world strand");
}
void LiveWorldShutdown::begin(){
    require_strand();
    if(order_.phase()!=Phase::fresh)throw std::logic_error("Live shutdown already begun");
    try{
        auto list=realms_->snapshot();
        for(auto& realm:list)realm.status=2;
        realms_->replace(std::move(list));
        owner_->stop_accepting();
        (void)sockets_.begin();
        order_.fenced();
    }catch(...){order_.block();throw;}
}
void LiveWorldShutdown::poll_transport(){
    auto receipts=receipts_;
    if(login_)(void)sockets_.request(Endpoint::login,[&]{
        login_->stop([receipts]{receipts->login.store(true,std::memory_order_release);});
    });
    if(world_)(void)sockets_.request(Endpoint::world,[&]{
        world_->stop([receipts](bool ok){receipts->world.store(ok?1U:2U,std::memory_order_release);});
    });
    if(receipts->login.load(std::memory_order_acquire))sockets_.report(Endpoint::login,true);
    if(auto result=receipts->world.load(std::memory_order_acquire))sockets_.report(Endpoint::world,result==1);
    // These upstream APIs dispatch onto their socket strands. Retrying a
    // failed notification/submission never fabricates a completion receipt.
    try{
        if(login_&&sockets_.state(Endpoint::login)==State::pending){
            if(login_->pending_authentication_delivery_failures())login_->retry_authentication_delivery_failures();
            if(login_->pending_handoff_disconnects())login_->retry_handoff_disconnects();
            if(login_->pending_replacement_disconnects())login_->retry_replacement_disconnects();
            if(login_->authentication_drain_error())login_->retry_authentication_drain();
        }
        if(world_&&sockets_.state(Endpoint::world)==State::pending){
            if(world_->pending_close_submissions())world_->retry_close_submissions();
            if(world_->pending_close_notifications())world_->retry_close_notifications();
            if(world_->pending_retained_lookup_delivery_failures())world_->retry_retained_lookup_delivery_failures();
        }
    }catch(...){
        // A retry submission may fail before it reaches the transport strand.
        // Keep the actual pending receipt and retry on the next poll.
    }
    (void)order_.transport_finished(sockets_);
}
LiveWorldShutdown::Phase LiveWorldShutdown::poll(){
    require_strand();
    try{
        switch(order_.phase()){
        case Phase::transport:poll_transport();break;
        case Phase::producers:
            if(order_.producers_fenced(inputs_.external_producers_fenced())){
                auto receipts=receipts_;
                // Non-idempotent upstream call; ambiguous exception blocks
                // automatic re-registration, and owners remain retained.
                root_->begin_shutdown_after_transport_closed(std::move(inputs_.trackers),
                    [receipts]{receipts->db.store(true,std::memory_order_release);});
            }
            break;
        case Phase::world:{
            const bool finished=root_->poll_shutdown(eternity::game::world_frame_tick_ms());
            (void)order_.world_finished(receipts_->db.load(std::memory_order_acquire),finished);
            break;
        }
        case Phase::release:
            if(!inputs_.socket_quiescent())break;
            // Releasing the WorldServer factory releases its captured root
            // and session owner. External aliases must be released as well.
            world_.reset();login_.reset();
            if(root_.use_count()!=1)break;
            root_.reset();
            (void)order_.resources_released(true);
            break;
        case Phase::owner:
            try{
                // Upstream checks all remaining sessions, transfers, zone
                // disconnects, runtime resources and retained gate leases.
                owner_->shutdown();
            }catch(const std::logic_error&){
                // A real outstanding owner lease is retryable; no success.
                break;
            }
            owner_.reset();
            order_.owner_finished();
            break;
        default:break;
        }
    }catch(...){order_.block();throw;}
    return order_.phase();
}
}
