#include "identity_gate.hpp"
#include <limits>
#include <stdexcept>
#include <utility>

namespace ep45::auth {
IdentityGate::IdentityGate(AccountStore store, IdentityVerifier verify)
    : store_(std::move(store)), verify_(std::move(verify)) {
    if (!verify_) throw std::invalid_argument("Game identity verifier is required");
}
Result IdentityGate::authenticate(std::string_view username, std::string_view password,
                                  std::uint64_t session_id) const noexcept {
    if (session_id == 0 ||
        session_id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
        return {};
    try {
        const auto local = store_.authenticate(username, password);
        if (local.status != 0 || local.user_uid <= 0) return {};
        if (!verify_(local.user_uid, username)) return {};
        return local;
    } catch (...) {
        // A missing SQL service, invalid identity, or local storage failure
        // must never issue an authenticated game session.
        return {};
    }
}
}
