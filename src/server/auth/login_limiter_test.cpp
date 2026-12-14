#include "login_limiter.hpp"
#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using ep45::auth::LoginLimiter;
using ep45::auth::LoginLimits;
using namespace std::chrono_literals;
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
int main() {
    try {
        const auto t = LoginLimiter::Clock::time_point{} + 1h;
        LoginLimiter accounts({2, 10, 20, 10, 60s});
        require(accounts.admit_at("one", "127.0.0.1", t), "First attempt");
        require(accounts.admit_at("one", "127.0.0.2", t+1s), "Second IP same account");
        require(!accounts.admit_at("one", "127.0.0.3", t+59s), "Account across IPs");
        require(accounts.admit_at("one", "127.0.0.3", t+60s), "Exact expiry boundary");
        require(!accounts.admit_at("one", "127.0.0.4", t+30s), "Clock regression clamped");

        LoginLimiter ips({10, 2, 20, 10, 60s});
        require(ips.admit_at("one", "127.0.0.1", t), "IP first");
        require(ips.admit_at("two", "127.0.0.1", t), "IP second");
        require(!ips.admit_at("three", "127.0.0.1", t), "IP across accounts");
        require(ips.admit_at("three", "127.0.0.2", t), "Independent IP");

        LoginLimiter bounded({10, 10, 20, 2, 60s});
        require(bounded.admit_at("one", "a", t), "First key");
        require(bounded.admit_at("two", "b", t), "Second key");
        require(!bounded.admit_at("three", "c", t), "Active key limit");
        require(bounded.admit_at("one", "a", t), "Existing key remains");
        require(bounded.admit_at("three", "c", t+60s), "Expired keys reclaimed");
        require(!bounded.admit_at("", "a", t+60s), "Empty username");
        require(!bounded.admit_at("one", "", t+60s), "Empty peer");

        LoginLimiter concurrent({100, 100, 7, 100, 60s});
        std::atomic<int> accepted{0};
        std::vector<std::jthread> workers;
        for (int i=0; i<32; ++i) workers.emplace_back([&,i] {
            if (concurrent.admit_at("u"+std::to_string(i), "ip", t)) ++accepted;
        });
        workers.clear();
        require(accepted == 7, "Concurrent global budget");
        require(!concurrent.admit_at("extra", "other", t), "Global budget across IPs");
        require(concurrent.admit_at("extra", "other", t+60s), "Global window recovery");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
