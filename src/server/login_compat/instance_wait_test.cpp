#include "zone_selector.hpp"
#include "eternity/game/world_thread_zones.hpp"
#include <asio/io_context.hpp>
#include <asio/post.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace game=eternity::game;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void rejects(F f) {
    bool rejected=false;
    try {f();}catch(const std::exception&){rejected=true;}
    require(rejected,"Invalid instance route accepted");
}
}
int main() {
    try {
        // Real upstream list, no substitute FIFO or runtime map backend.
        game::ConfiguredMap map{};map.settings.create_type=1;
        game::RuntimeZone first,second;first.map=&map;second.map=&map;
        game::WorldThreadZones queue;
        queue.enqueue_wait(first);queue.enqueue_wait(second);
        rejects([&]{queue.enqueue_wait(first);});
        require(queue.pending_count()==2 && queue.active_count()==0,"Pending instance count differs");
        require(queue.promote(100)==2 && queue.pending_count()==0,"Original promotion failed");
        std::vector<game::RuntimeZone*> order;
        queue.visit_active([&](auto& zone){order.push_back(&zone);});
        require(order==std::vector<game::RuntimeZone*>{&first,&second},"Instance promotion not FIFO");
        rejects([&]{queue.enqueue_wait(first);});
        require(!queue.primary_shutdown_ready(),"Live instances ignored by shutdown");
        queue.remove_active(first);queue.remove_active(second);
        require(queue.primary_shutdown_ready() && queue.active_count()==0,"Instance list not drained");

        asio::io_context io;
        ep45::world::Root::Strand strand(asio::make_strand(io));
        auto maps=std::make_shared<game::ServerMaps>();
        ep45::world::ZoneSelector selector(strand,maps,[](auto&,auto){});
        rejects([&]{selector.enqueue_wait(first);});
        asio::post(strand,[&]{
            selector.require_unbound(strand,maps);
            rejects([&]{selector.enqueue_wait(first);});
            rejects([&]{selector.require_unbound(strand,std::make_shared<game::ServerMaps>());});
        });
        io.run();
        std::cout<<"Actual instance wait list and unbound route checks passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
