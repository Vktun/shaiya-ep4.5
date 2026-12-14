#include "account_store.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unistd.h>

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class F> void rejects(F f) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Expected rejection");
}
int main() {
    char pattern[] = "/tmp/ep45-auth-test-XXXXXX";
    const auto* created = mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path directory(created);
    try {
        ep45::auth::AccountStore store(directory / "accounts.sqlite");
        store.initialize();
        store.create("tester", "Fixture9!", 42);
        store.create("second", "Fixture9!", 43);
        auto r = store.authenticate("tester", "Fixture9!");
        require(r.status == 0 && r.user_uid == 42, "Valid login");
        for (auto name : {"tester", "missing", "Tester"}) {
            r = store.authenticate(name, "Wrong123!");
            require(r.status == -3 && r.user_uid == 0, "Generic rejection");
        }
        require(store.authenticate("tester", "Fixture9!extra").status != 0, "No truncation");
        rejects([&] { store.create("tester", "Another9!", 44); });
        rejects([&] { store.create("other", "Another9!", 42); });
        rejects([&] { store.create("bad", "short", 45); });
        rejects([&] { store.create("bad", "Another9!", 0); });
        store.set_enabled("tester", false);
        require(store.authenticate("tester", "Fixture9!").status != 0, "Disabled account");
        store.set_enabled("tester", true);
        require(store.authenticate("tester", "Fixture9!").user_uid == 42, "Enabled account");
        require(store.authenticate("second", "Fixture9!").user_uid == 43, "Separate identity");
        std::filesystem::remove_all(directory);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        std::filesystem::remove_all(directory);
        return 1;
    }
}
