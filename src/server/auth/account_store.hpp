#pragma once
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace ep45::auth {
struct Result {
    std::int32_t status = -3;
    std::int32_t user_uid = 0;
};

// A separate credential store. UserUID must already belong to the operator's
// authorized test game database. This class does not allocate game identities.
class AccountStore {
public:
    explicit AccountStore(std::filesystem::path database);
    void initialize() const;
    void create(std::string_view username, std::string_view password, std::int32_t user_uid) const;
    void set_enabled(std::string_view username, bool enabled) const;
    Result authenticate(std::string_view username, std::string_view password) const;
private:
    std::filesystem::path database_;
};
}
