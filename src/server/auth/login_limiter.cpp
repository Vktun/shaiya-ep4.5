#include "login_limiter.hpp"
#include <stdexcept>

namespace ep45::auth {
LoginLimiter::LoginLimiter(LoginLimits limits) : limits_(limits) {
    if (!limits.per_account || !limits.per_ip || !limits.global || !limits.max_keys ||
        limits.window <= std::chrono::seconds::zero() || limits.window > std::chrono::hours(24))
        throw std::invalid_argument("Invalid login limits");
}
void LoginLimiter::prune(Queue& queue, Clock::time_point now) const {
    while (!queue.empty() && now - queue.front() >= limits_.window)
        queue.pop_front();
}
void LoginLimiter::prune(Buckets& buckets, Clock::time_point now) const {
    for (auto it = buckets.begin(); it != buckets.end();) {
        prune(it->second, now);
        if (it->second.empty()) it = buckets.erase(it);
        else ++it;
    }
}
bool LoginLimiter::admit(std::string_view username, std::string_view peer) {
    return admit_at(username, peer, Clock::now());
}
bool LoginLimiter::admit_at(std::string_view username, std::string_view peer, Clock::time_point now) {
    if (peer.empty() || peer.size() > 45 || username.empty() || username.size() > 12)
        return false;
    for (unsigned char c : username) if (c < 33 || c > 126) return false;
    std::lock_guard lock(mutex_);
    // Calls can obtain timestamps in a different order than they acquire the mutex.
    // Clamp to the last observed time so expiry and queue ordering remain monotonic.
    if (now < last_) now = last_;
    last_ = now;
    prune(global_, now);
    prune(accounts_, now);
    prune(peers_, now);
    if (global_.size() >= limits_.global) return false;
    const std::string account(username), address(peer);
    auto a = accounts_.find(account);
    auto p = peers_.find(address);
    if ((a != accounts_.end() && a->second.size() >= limits_.per_account) ||
        (p != peers_.end() && p->second.size() >= limits_.per_ip)) return false;
    if ((a == accounts_.end() && accounts_.size() >= limits_.max_keys) ||
        (p == peers_.end() && peers_.size() >= limits_.max_keys)) return false;
    // An allocation failure propagates to the caller, which rejects authentication.
    accounts_[account].push_back(now);
    peers_[address].push_back(now);
    global_.push_back(now);
    return true;
}
}
