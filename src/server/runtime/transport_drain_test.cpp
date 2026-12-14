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

        Drain failed(false);
        failed.begin();
        require(failed.report(E::login, false) && failed.terminal() && !failed.successful(),
                "Stop submission failure");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
