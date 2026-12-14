#pragma once
#include "account_store.hpp"
#include <functional>
#include <string_view>

namespace ep45::auth {
// The verifier must read the game identity from the authorized SQL database.
// It returns true only for the exact username/UID pair. No identity creation.
using IdentityVerifier = std::function<bool(std::int32_t, std::string_view)>;

class IdentityGate {
public:
    IdentityGate(AccountStore store, IdentityVerifier verify);
    Result authenticate(std::string_view username, std::string_view password,
                        std::uint64_t session_id) const noexcept;
private:
    AccountStore store_;
    IdentityVerifier verify_;
};
}
