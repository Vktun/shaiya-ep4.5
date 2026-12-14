#include "account_store.hpp"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sqlite3.h>
#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace ep45::auth {
namespace {
constexpr int iterations = 600000;
using Salt = std::array<unsigned char, 16>;
using Hash = std::array<unsigned char, 32>;
struct Connection {
    sqlite3* db = nullptr;
    explicit Connection(const std::filesystem::path& path, bool create = false) {
        const int flags = SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0);
        if (sqlite3_open_v2(path.string().c_str(), &db, flags, nullptr) != SQLITE_OK) {
            if (db) sqlite3_close(db);
            throw std::runtime_error("Cannot open credential database");
        }
        sqlite3_busy_timeout(db, 5000);
    }
    ~Connection() { sqlite3_close(db); }
    Connection(const Connection&) = delete;
};
struct Statement {
    sqlite3_stmt* stmt = nullptr;
    Statement(sqlite3* db, const char* sql) {
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
            throw std::runtime_error("Cannot prepare account statement");
    }
    ~Statement() { sqlite3_finalize(stmt); }
    Statement(const Statement&) = delete;
};
void checked(int rc) {
    if (rc != SQLITE_OK) throw std::runtime_error("Credential database bind failed");
}
void bind_text(sqlite3_stmt* stmt, int index, std::string_view value) {
    checked(sqlite3_bind_text(stmt, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT));
}
void execute(sqlite3* db, const char* sql) {
    if (sqlite3_exec(db, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw std::runtime_error("Credential database operation failed");
}
bool valid(std::string_view value) {
    if (value.empty() || value.size() > 12) return false;
    for (unsigned char c : value) if (c < 33 || c > 126) return false;
    return true;
}
Hash derive(std::string_view password, const Salt& salt) {
    Hash hash{};
    if (PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()),
        salt.data(), static_cast<int>(salt.size()), iterations, EVP_sha256(),
        static_cast<int>(hash.size()), hash.data()) != 1)
        throw std::runtime_error("Credential derivation failed");
    return hash;
}
}
AccountStore::AccountStore(std::filesystem::path database) : database_(std::move(database)) {}
void AccountStore::initialize() const {
    Connection c(database_, true);
    execute(c.db, "CREATE TABLE IF NOT EXISTS accounts ("
        "username TEXT PRIMARY KEY COLLATE BINARY NOT NULL,"
        "user_uid INTEGER UNIQUE NOT NULL CHECK(user_uid BETWEEN 1 AND 2147483647),"
        "salt BLOB NOT NULL CHECK(length(salt)=16),"
        "verifier BLOB NOT NULL CHECK(length(verifier)=32),"
        "iterations INTEGER NOT NULL CHECK(iterations=600000),"
        "enabled INTEGER NOT NULL DEFAULT 1 CHECK(enabled IN (0,1)))");
}
void AccountStore::create(std::string_view username, std::string_view password, std::int32_t uid) const {
    if (!valid(username) || !valid(password) || password.size() < 8 || uid <= 0)
        throw std::invalid_argument("Expected printable ASCII username 1-12, password 8-12, and positive existing UserUID");
    Salt salt{};
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1)
        throw std::runtime_error("Cannot generate credential salt");
    const auto hash = derive(password, salt);
    Connection c(database_);
    Statement s(c.db, "INSERT INTO accounts(username,user_uid,salt,verifier,iterations) VALUES(?,?,?,?,?)");
    bind_text(s.stmt, 1, username);
    checked(sqlite3_bind_int(s.stmt, 2, uid));
    checked(sqlite3_bind_blob(s.stmt, 3, salt.data(), salt.size(), SQLITE_TRANSIENT));
    checked(sqlite3_bind_blob(s.stmt, 4, hash.data(), hash.size(), SQLITE_TRANSIENT));
    checked(sqlite3_bind_int(s.stmt, 5, iterations));
    if (sqlite3_step(s.stmt) != SQLITE_DONE)
        throw std::runtime_error("Account creation failed (possibly duplicate username or UserUID)");
}
void AccountStore::set_enabled(std::string_view username, bool enabled) const {
    if (!valid(username)) throw std::invalid_argument("Invalid username");
    Connection c(database_);
    Statement s(c.db, "UPDATE accounts SET enabled=? WHERE username=?");
    checked(sqlite3_bind_int(s.stmt, 1, enabled ? 1 : 0));
    bind_text(s.stmt, 2, username);
    if (sqlite3_step(s.stmt) != SQLITE_DONE || sqlite3_changes(c.db) != 1)
        throw std::runtime_error("Account update failed");
}
Result AccountStore::authenticate(std::string_view username, std::string_view password) const {
    if (!valid(username) || !valid(password)) return {};
    Connection c(database_);
    Statement s(c.db, "SELECT user_uid,salt,verifier,iterations,enabled FROM accounts WHERE username=?");
    bind_text(s.stmt, 1, username);
    const int rc = sqlite3_step(s.stmt);
    Salt salt{};
    Hash expected{};
    std::int32_t uid = 0;
    bool enabled = false;
    if (rc == SQLITE_ROW) {
        const auto raw_uid = sqlite3_column_int64(s.stmt, 0);
        if (raw_uid <= 0 || raw_uid > 2147483647 ||
            sqlite3_column_bytes(s.stmt, 1) != static_cast<int>(salt.size()) ||
            sqlite3_column_bytes(s.stmt, 2) != static_cast<int>(expected.size()) ||
            sqlite3_column_int(s.stmt, 3) != iterations)
            throw std::runtime_error("Invalid credential record");
        uid = static_cast<std::int32_t>(raw_uid);
        const auto* a = static_cast<const unsigned char*>(sqlite3_column_blob(s.stmt, 1));
        const auto* b = static_cast<const unsigned char*>(sqlite3_column_blob(s.stmt, 2));
        if (!a || !b) throw std::runtime_error("Invalid credential record");
        std::copy_n(a, salt.size(), salt.begin());
        std::copy_n(b, expected.size(), expected.begin());
        enabled = sqlite3_column_int(s.stmt, 4) == 1;
    } else if (rc != SQLITE_DONE) {
        throw std::runtime_error("Credential database read failed");
    }
    // Run the KDF even for missing or disabled accounts; do not expose distinct errors.
    auto actual = derive(password, salt);
    const bool match = CRYPTO_memcmp(actual.data(), expected.data(), actual.size()) == 0;
    OPENSSL_cleanse(actual.data(), actual.size());
    return match && enabled && uid > 0 ? Result{0, uid} : Result{};
}
}
