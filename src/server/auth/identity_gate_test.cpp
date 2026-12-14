#include "identity_gate.hpp"
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>

void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
int main() {
    char pattern[] = "/tmp/ep45-identity-test-XXXXXX";
    const char* dir = mkdtemp(pattern);
    if (!dir) return 1;
    const std::filesystem::path root(dir);
    try {
        ep45::auth::AccountStore store(root / "accounts.sqlite");
        store.initialize();
        store.create("testuser", "Fixture9!", 42);
        int queries = 0;
        bool exists = true;
        bool unavailable = false;
        ep45::auth::IdentityGate gate(store,
            [&](std::int32_t uid, std::string_view name) {
                ++queries;
                if (unavailable) throw std::runtime_error("SQL unavailable");
                return exists && uid == 42 && name == "testuser";
            });
        auto valid = gate.authenticate("testuser", "Fixture9!", 1);
        require(valid.status == 0 && valid.user_uid == 42 && queries == 1, "Matching game identity");
        require(gate.authenticate("testuser", "Incorrect9!", 2).user_uid == 0, "Wrong password");
        require(gate.authenticate("unknown", "Fixture9!", 3).user_uid == 0, "Unknown account");
        require(gate.authenticate("testuser", "Fixture9!", 0).user_uid == 0, "Invalid session");
        require(gate.authenticate("testuser", "Fixture9!", std::numeric_limits<std::uint64_t>::max()).user_uid == 0, "Overflow session");
        require(queries == 1, "Invalid local credentials must not query game identity");
        exists = false;
        require(gate.authenticate("testuser", "Fixture9!", 4).status != 0, "Unbound or changed identity");
        unavailable = true;
        require(gate.authenticate("testuser", "Fixture9!", 5).status != 0, "SQL outage fails closed");
        unavailable = false;
        exists = true;
        store.set_enabled("testuser", false);
        require(gate.authenticate("testuser", "Fixture9!", 6).status != 0 && queries == 3, "Disabled account");
        ep45::auth::IdentityGate missing(ep45::auth::AccountStore(root / "missing.sqlite"),
            [](auto, auto) { return true; });
        require(missing.authenticate("testuser", "Fixture9!", 7).status != 0, "Missing local store");
        std::filesystem::remove_all(root);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        std::filesystem::remove_all(root);
        return 1;
    }
}
