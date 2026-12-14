#include "identity_gate.hpp"
#include "login_limiter.hpp"
#include "launch_options.hpp"
#include "map_bootstrap.hpp"
#include "transport_drain.hpp"
#include "eternity/net/login_server.hpp"
#include "eternity/net/world_server.hpp"
#include "eternity/session/registry.hpp"
#include "eternity/game/world_assets.hpp"
#include "eternity/game/map_config.hpp"
#include "eternity/storage/sql_server.hpp"
#include <asio.hpp>
#include <array>
#include <csignal>
#include <chrono>
#include <functional>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace game = eternity::game;
namespace net = eternity::net;
namespace session = eternity::session;
using eternity::storage::Parameter;
using eternity::storage::SqlServer;
using eternity::storage::SqlServerConfig;

bool matches(const SqlServerConfig& config, std::int32_t uid, std::string_view username) {
    SqlServer sql(config);
    const std::array<Parameter, 2> args{static_cast<std::int64_t>(uid), std::string(username)};
    const auto rows = sql.query(
        "SELECT UserUID, UserID FROM PS_UserData.dbo.Users_Master WHERE UserUID=? OR UserID=?;", args);
    if (rows.size() != 1 || rows[0].rows.size() != 1 || rows[0].rows[0].size() != 2)
        return false;
    const auto& row = rows[0].rows[0];
    return row[0] && row[1] && *row[0] == std::to_string(uid) && *row[1] == username;
}

// Owns the asset catalog for the entire roster server lifetime. This mode uses
// existing character commands; it does not create a live world or zone owner.
class RosterEndpoint {
public:
    RosterEndpoint(asio::io_context& io, std::shared_ptr<session::Registry> sessions,
                   const SqlServerConfig& config, const ep45::auth::LaunchOptions& launch) {
        if (!std::filesystem::is_regular_file(launch.map_ini))
            throw std::runtime_error("Missing original Map.ini");
        (void)ep45::world::checked_map_configuration(launch.map_ini);
        SqlServer database(config);
        assets_ = game::WorldAssets::load(database, launch.map_ini);
        (void)ep45::world::prepare_map_environments(assets_->maps, std::cout);
        auto starts = game::read_start_positions(launch.map_ini);
        auto rules = std::make_shared<game::CreationRules>(
            game::CreationRules::load(assets_->definitions, std::move(starts)));
        const auto base = game::load_world_base(database);
        auto ids = std::make_shared<game::ItemIds>(0);
        auto commands = std::make_shared<game::CharacterCommands>(
            config, game::CharacterCommandOptions{launch.database_id, base, "PS_GameData"},
            rules, ids);
        net::WorldServerOptions options;
        options.address = "127.0.0.1";
        options.port = 30810;
        options.realm = 0;
        options.maximum_connections = 16;
        options.database_workers = 2;
        server_ = std::make_unique<net::WorldServer>(
            io, options, sessions,
            [config, base, id = launch.database_id](const session::LoginSession& account) {
                SqlServer db(config);
                return game::Characters(db, id, base).load(account.user_id);
            },
            [commands](const session::LoginSession& account, game::CharacterRoster& roster,
                       const net::Packet& packet) {
                return commands->execute(account.user_id, account.username, roster, packet);
            });
    }
    net::WorldServer& server() { return *server_; }
private:
    std::shared_ptr<game::WorldAssets> assets_;
    std::unique_ptr<net::WorldServer> server_;
};
}

int main(int argc, char** argv) {
    ep45::auth::LaunchOptions launch;
    try {
        std::vector<std::string_view> args;
        for (int i=1; i<argc; ++i) args.emplace_back(argv[i]);
        launch = ep45::auth::parse_launch_options(args);
    } catch (const std::invalid_argument&) {
        std::cerr << "Usage: ep45-login-probe --isolated-test <accounts.sqlite> [port]\n"
                  << "       ep45-login-probe --isolated-roster <accounts.sqlite> <Map.ini> [database-id]\n";
        return 2;
    }
    try {
        const auto config = SqlServerConfig::from_environment();
        if (config.server != "127.0.0.1" && config.server != "localhost")
            throw std::runtime_error("Only a local isolated SQL server is allowed");
        SqlServer sql(config);
        (void)sql.query("SELECT TOP (0) UserUID, UserID FROM PS_UserData.dbo.Users_Master;");
        if (!std::filesystem::is_regular_file(launch.accounts))
            throw std::runtime_error("Initialize the local credential store first");
        auto gate = std::make_shared<const ep45::auth::IdentityGate>(
            ep45::auth::AccountStore(launch.accounts),
            [config](std::int32_t uid, std::string_view name) { return matches(config, uid, name); });
        auto limiter = std::make_shared<ep45::auth::LoginLimiter>();
        asio::io_context io;
        auto sessions = std::make_shared<session::Registry>();
        net::LoginServerOptions login;
        login.address = "127.0.0.1";
        login.port = launch.login_port;
        login.maximum_connections = 16;
        login.database_workers = 2;
        login.realms = {{0, 2, 0, 16, "EP4.5 Test"}};
        auto realms = std::make_shared<eternity::auth::RealmDirectory>(login.realms);
        std::unique_ptr<RosterEndpoint> roster;
        if (launch.mode == ep45::auth::LaunchOptions::Mode::roster) {
            roster = std::make_unique<RosterEndpoint>(io, sessions, config, launch);
        }
        net::LoginServer server(io, login,
            [gate, limiter](const eternity::auth::Credentials& credentials, std::uint64_t session_id,
                           const std::string& ip) -> eternity::auth::LoginResult {
                try {
                    if (!limiter->admit(credentials.username, ip)) return {-3, 0};
                } catch (...) { return {-3, 0}; }
                const auto result = gate->authenticate(credentials.username, credentials.password, session_id);
                return {result.status, result.user_uid};
            }, sessions, realms);
        // Both socket strands execute on this one io.run() thread.
        using Drain = ep45::runtime::TransportDrain;
        using Endpoint = Drain::Endpoint;
        auto drain = std::make_shared<Drain>(static_cast<bool>(roster));
        asio::steady_timer shutdown_poll(io);
        std::function<void()> poll;
        auto complete = [drain, &shutdown_poll](Endpoint endpoint, bool ok) {
            if (!drain->report(endpoint, ok)) return;
            if (drain->terminal()) {
                asio::error_code ignored;
                shutdown_poll.cancel(ignored);
            }
        };
        asio::signal_set signals(io, SIGINT, SIGTERM);
        auto submit_stops = [&] {
            if (!drain->request(Endpoint::login, [&] {
                server.stop([complete] { complete(Endpoint::login, true); });
            })) std::cerr << "Login stop submission failed; retrying.\n";
            if (roster && !drain->request(Endpoint::world, [&] {
                roster->server().stop([complete](bool ok) { complete(Endpoint::world, ok); });
            })) std::cerr << "World stop submission failed; retrying.\n";
        };
        poll = [&] {
            if (drain->terminal()) return;
            shutdown_poll.expires_after(std::chrono::milliseconds(250));
            shutdown_poll.async_wait([&](const asio::error_code& error) {
                if (error || drain->terminal()) return;
                submit_stops();
                // Retry only actual retained work, never mark it completed.
                try {
                    if (drain->state(Endpoint::login) == Drain::State::pending) {
                        if (server.pending_authentication_delivery_failures()) server.retry_authentication_delivery_failures();
                        if (server.pending_handoff_disconnects()) server.retry_handoff_disconnects();
                        if (server.pending_replacement_disconnects()) server.retry_replacement_disconnects();
                        if (server.authentication_drain_error()) server.retry_authentication_drain();
                    }
                    if (roster && drain->state(Endpoint::world) == Drain::State::pending) {
                        auto& world = roster->server();
                        if (world.pending_close_submissions()) world.retry_close_submissions();
                        if (world.pending_close_notifications()) world.retry_close_notifications();
                        if (world.pending_retained_lookup_delivery_failures()) world.retry_retained_lookup_delivery_failures();
                    }
                } catch (...) {
                    std::cerr << "Transport shutdown retry failed; cleanup is still pending.\n";
                }
                poll();
            });
        };
        auto begin_shutdown = [&] {
            (void)drain->begin();
            asio::error_code ignored;
            signals.cancel(ignored);
            realms->replace({{0, 2, 0, 16, "EP4.5 Test"}});
            submit_stops();
            poll();
        };
        signals.async_wait([&](const asio::error_code& error, int) {
            if (!error) begin_shutdown();
        });
        bool runtime_failed = false;
        try {
            // Both servers bind their acceptors during construction. Start may
            // post handlers, so even a partial start must use the real drain.
            if (roster) {
                roster->server().start();
                realms->replace({{0, 0, 0, 16, "EP4.5 Test"}});
            }
            server.start();
            std::cout << "EP4.5 isolated login on 127.0.0.1:" << server.port()
                      << (roster ? " (roster endpoint 127.0.0.1:30810; gameplay unavailable)"
                                 : " (realm offline)") << std::endl;
            io.run();
        } catch (...) {
            runtime_failed = true;
            std::cerr << "Isolated startup or transport handler failed; draining.\n";
        }
        if (!drain->terminal()) {
            // A handler exception does not stop the context. A naturally
            // exhausted context does require restart before new work.
            runtime_failed = true;
            if (io.stopped()) io.restart();
            begin_shutdown();
            // A prior failure may have interrupted begin_shutdown/poll after
            // marking the drain started. Ensure submissions and polling resume.
            submit_stops();
            poll();
            io.run();
        }
        if (!drain->successful()) {
            std::cerr << "Transport shutdown did not complete successfully.\n";
            return 1;
        }
        std::cout << "Login and roster transport drained (no live world save claim).\n";
        return runtime_failed ? 1 : 0;
    } catch (...) {
        std::cerr << "Isolated EP4.5 startup failed. Check local SQL, credentials, assets and ports.\n";
        return 1;
    }
}
