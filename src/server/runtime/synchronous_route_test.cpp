#include "synchronous_route.hpp"
#include <iostream>
#include <stdexcept>
void require(bool value) { if (!value) throw std::runtime_error("Route mismatch"); }
int main() {
    try {
        ep45::runtime::SynchronousRoute<std::function<void()>> route;
        int calls = 0;
        route.run([&]{++calls;},[&]{
            auto current=route.take();
            route.run([&]{calls+=10;},[&]{route.take()();});
            current();
        });
        require(calls==11);
        bool failed=false;
        try { route.run([]{},[]{}); } catch (const std::logic_error&) { failed=true; }
        require(failed);
        failed=false;
        try { route.run([]{},[]{throw std::runtime_error("wrapper failed");}); }
        catch (const std::runtime_error&) { failed=true; }
        require(failed);
        failed=false;
        try { (void)route.take(); } catch (const std::logic_error&) { failed=true; }
        require(failed);
        route.run([&]{++calls;},[&]{route.take()();});
        require(calls==12);
        return 0;
    } catch(const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
}
