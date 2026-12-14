#pragma once
#include <chrono>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ep45::auth {
struct LoginLimits {
    std::size_t per_account = 5;
    std::size_t per_ip = 20;
    std::size_t global = 60;
    std::size_t max_keys = 1024;
    std::chrono::seconds window{60};
};

// Counts admitted authentication attempts, regardless of outcome.
// Uses a bounded sliding window and monotonic time; no eviction of active keys.
class LoginLimiter {
public:
    using Clock = std::chrono::steady_clock;
    explicit LoginLimiter(LoginLimits limits = {});
    bool admit(std::string_view username, std::string_view peer);
    bool admit_at(std::string_view username, std::string_view peer, Clock::time_point now);
private:
    using Queue = std::deque<Clock::time_point>;
    using Buckets = std::unordered_map<std::string, Queue>;
    LoginLimits limits_;
    std::mutex mutex_;
    Buckets accounts_, peers_;
    Queue global_;
    Clock::time_point last_{Clock::time_point::min()};
    void prune(Queue& queue, Clock::time_point now) const;
    void prune(Buckets& buckets, Clock::time_point now) const;
};
}
