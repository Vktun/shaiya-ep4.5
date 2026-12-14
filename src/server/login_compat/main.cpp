#include "identity_gate.hpp"
#include "login_limiter.hpp"
#include "eternity/net/login_server.hpp"
#include "eternity/storage/sql_server.hpp"
#include <asio.hpp>
#include <array>
#include <charconv>
#include <csignal>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using eternity::storage::Parameter;
using eternity::storage::SqlServer;
using eternity::storage::SqlServerConfig;

bool matches(const SqlServerConfig& config, std::int32_t uid, std::string_view username) {
    SqlServer sql(config);
    const std::array<Parameter, 1> args{static_cast<std::int64_t>(uid)};
    const auto rows = sql.query(
        "SELECT UserUID, UserID FROM PS_UserData.dbo.Users_Master WHERE UserUID=?;", args);
    if (rows.size() != 1 || rows[0].rows.size() != 1 || rows[0].rows[0].size() != 2)
        return false;
    const auto& row = rows[0].rows[0];
    return row[0] && row[1] && *row[0] == std::to_string(uid) && *row[1] == username;
}
std::uint16_t port(std::string_view input) {
    unsigned value = 0;
    const auto r = std::from_chars(input.data(), input.data() + input.size(), value);
    if (r.ec != std::errc{} || r.ptr != input.data() + input.size() || value > 65535)
        throw std::invalid_argument("Port must be between 0 and 65535");
    return static_cast<std::uint16_t>(value);
}
}
int main(int argc, char** argv) {
    try {
        if (argc < 3 || argc > 4 || std::string_view(argv[1]) != "--isolated-test") {
            std::cerr << "Usage: ep45-login-probe --isolated-test <accounts.sqlite> [port]\n";
            return 2;
        }
        const auto config = SqlServerConfig::from_environment();
        // Check schema and connectivity before accepting a client.
        SqlServer sql(config);
        (void)sql.query("SELECT TOP (0) UserUID, UserID FROM PS_UserData.dbo.Users_Master;");
        ep45::auth::AccountStore store(argv[2]);
        if (!std::filesystem::is_regular_file(argv[2]))
            throw std::runtime_error("Initialize the local credential store first");
        auto gate = std::make_shared<const ep45::auth::IdentityGate>(std::move(store),
            [config](std::int32_t uid, std::string_view name) { return matches(config, uid, name); });
        auto limiter = std::make_shared<ep45::auth::LoginLimiter>();
        asio::io_context io;
        eternity::net::LoginServerOptions options;
        options.address = "127.0.0.1";
        options.port = argc == 4 ? port(argv[3]) : 30800;
        options.maximum_connections = 16;
        options.database_workers = 2;
        // This probe cannot transfer a session to a live world.
        options.realms = {{0, 2, 0, 16, "EP4.5 Test"}};
        eternity::net::LoginServer server(io, options,
            [gate, limiter](const eternity::auth::Credentials& credentials, std::uint64_t session_id,
                   const std::string& ip) -> eternity::auth::LoginResult {
                try {
                    if (!limiter->admit(credentials.username, ip)) return {-3, 0};
                } catch (...) { return {-3, 0}; }
                const auto result = gate->authenticate(credentials.username, credentials.password, session_id);
                return {result.status, result.user_uid};
            });
        asio::signal_set signals(io, SIGINT, SIGTERM);
        signals.async_wait([&server](const asio::error_code& error, int) {
            if (!error) server.stop();
        });
        server.start();
        std::cout << "EP4.5 isolated login probe on 127.0.0.1:" << server.port()
                  << " (realm offline; no world service)" << std::endl;
        io.run();
        return 0;
    } catch (...) {
        // SQL exceptions may contain environment-specific details; avoid dumping them.
        std::cerr << "Login probe failed. Check local account store and isolated SQL configuration.\n";
        return 1;
    }
}
