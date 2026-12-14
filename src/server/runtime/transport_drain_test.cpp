#include "transport_drain.hpp"
#include <iostream>
#include <stdexcept>

using Drain = ep45::runtime::TransportDrain;
using E = Drain::Endpoint;
using S = Drain::State;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
int main() {
    try {
        Drain both(true);
        require(!both.terminal() && !both.successful(), "No premature completion");
        require(!both.report(E::login, true), "Reject unsolicited notification");
        require(both.begin() && !both.begin(), "One-shot shutdown");
        require(both.state(E::world) == S::pending, "World must drain");
        require(both.report(E::world, true), "World callback");
        require(!both.terminal(), "Wait for login DB work");
        require(!both.report(E::world, false), "Duplicate callback ignored");
        require(both.report(E::login, true), "Login callback");
        require(both.terminal() && both.successful(), "Both completed");

        Drain reverse(true);
        reverse.begin();
        require(reverse.report(E::login, true) && !reverse.terminal(), "Wait for world closes");
        require(reverse.report(E::world, false), "Application close failure");
        require(reverse.terminal() && !reverse.successful(), "Failure remains failure");
        require(!reverse.report(E::world, true) && !reverse.successful(), "No fabricated recovery");

        Drain login_only(false);
        login_only.begin();
        require(login_only.state(E::world) == S::absent, "No world endpoint");
        require(!login_only.report(E::world, true), "Reject absent endpoint callback");
        require(login_only.report(E::login, true) && login_only.successful(), "Login-only drain");

        Drain world_only(false,true);
        require(world_only.begin() && !world_only.terminal(),"Wait for real world stop");
        require(world_only.state(E::login)==S::absent,"No login endpoint");
        require(!world_only.report(E::login,true),"Absent login has no receipt");
        require(world_only.request(E::login,[]{throw std::runtime_error("must not submit");}),
                "Absent login is not submitted");
        require(world_only.report(E::world,false) && world_only.terminal() &&
                !world_only.successful(),"World-only failure is not success");
        Drain none(false,false);
        require(!none.terminal(),"Absent endpoints still need shutdown fence");
        require(none.begin() && none.successful(),"No listeners to drain");
        require(!none.report(E::login,true) && !none.report(E::world,true),
                "No fabricated receipts for absent listeners");

        Drain failed(false);
        failed.begin();
        require(!failed.request(E::login, [] { throw std::runtime_error("submit failed"); }),
                "Stop submission failure");
        require(!failed.terminal() && failed.state(E::login) == S::pending,
                "Rejected submission is not a completion");
        int submissions=0;
        require(failed.request(E::login,[&]{++submissions;}) &&
                failed.request(E::login,[&]{++submissions;}) && submissions==1,
                "Accepted stop registration must not be duplicated");
        require(!failed.terminal(),"Wait for real completion");
        require(failed.report(E::login,true) && failed.successful(),"Retried submission drained");
        Drain synchronous(false);
        synchronous.begin();
        require(synchronous.request(E::login,[&]{synchronous.report(E::login,true);}) &&
                synchronous.successful(),"Synchronous stop callback supported");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
