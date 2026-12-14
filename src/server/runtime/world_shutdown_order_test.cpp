#include "world_shutdown_order.hpp"
#include <iostream>
#include <stdexcept>

using ep45::runtime::WorldShutdownOrder;
using ep45::runtime::TransportDrain;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("World shutdown order mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::logic_error&){return;}throw std::runtime_error("Out-of-order shutdown accepted");}
}
int main(){
    try{
        using Phase=WorldShutdownOrder::Phase;
        using Endpoint=TransportDrain::Endpoint;
        WorldShutdownOrder order;
        reject([&]{order.owner_finished();});
        reject([&]{order.producers_fenced(true);});
        order.fenced();
        TransportDrain sockets(true);sockets.begin();
        sockets.request(Endpoint::login,[]{});
        sockets.report(Endpoint::login,true);
        check(!order.transport_finished(sockets)&&order.phase()==Phase::transport);
        sockets.request(Endpoint::world,[]{});
        sockets.report(Endpoint::world,true);
        check(order.transport_finished(sockets));
        check(!order.producers_fenced(false));reject([&]{order.world_finished(true,true);});
        check(order.producers_fenced(true));
        check(!order.world_finished(false,true));
        check(!order.world_finished(true,false));
        check(order.world_finished(true,true));
        reject([&]{order.owner_finished();});
        check(!order.resources_released(false)&&order.resources_released(true));
        order.owner_finished();check(order.successful());
        WorldShutdownOrder failed;failed.fenced();
        TransportDrain bad(true);bad.begin();bad.report(Endpoint::login,true);bad.report(Endpoint::world,false);
        check(!failed.transport_finished(bad)&&failed.phase()==Phase::blocked);
        reject([&]{failed.producers_fenced(true);});check(!failed.successful());
        WorldShutdownOrder no_listeners;no_listeners.fenced();
        TransportDrain absent(false,false);absent.begin();
        check(no_listeners.transport_finished(absent));
        check(!no_listeners.producers_fenced(false));
        check(no_listeners.producers_fenced(true));
        check(!no_listeners.world_finished(false,true));
        check(no_listeners.world_finished(true,true));
        check(!no_listeners.resources_released(false));
        check(no_listeners.resources_released(true));
        no_listeners.owner_finished();check(no_listeners.successful());
        WorldShutdownOrder interrupted;interrupted.fenced();interrupted.block();
        reject([&]{interrupted.owner_finished();});
        std::cout<<"World shutdown ordering, callback gates and fail-closed transitions passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
