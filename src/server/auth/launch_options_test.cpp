#include "launch_options.hpp"
#include <initializer_list>
#include <iostream>
#include <stdexcept>
using ep45::auth::LaunchOptions;
using ep45::auth::parse_launch_options;
LaunchOptions parse(std::initializer_list<std::string_view> args) {
    return parse_launch_options({args.begin(), args.size()});
}
void require(bool ok) { if (!ok) throw std::runtime_error("Unexpected launch options"); }
void reject(std::initializer_list<std::string_view> args) {
    try { (void)parse(args); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Expected invalid arguments");
}
int main() {
    try {
        auto p = parse({"--isolated-test", "accounts.sqlite"});
        require(p.mode == LaunchOptions::Mode::login_only && p.login_port == 30800 && p.map_ini.empty());
        require(parse({"--isolated-test", "accounts.sqlite", "0"}).login_port == 0);
        p = parse({"--isolated-roster", "accounts.sqlite", "data/Map.ini", "2"});
        require(p.mode == LaunchOptions::Mode::roster && p.database_id == 2 && p.login_port == 30800);
        require(p.map_ini == "data/Map.ini");
        reject({});
        reject({"--serve", "accounts.sqlite"});
        reject({"--isolated-roster", "accounts.sqlite"});
        reject({"--isolated-roster", "accounts.sqlite", "Map.ini", "0"});
        reject({"--isolated-roster", "accounts.sqlite", "Map.ini", "256"});
        reject({"--isolated-roster", "accounts.sqlite", ""});
        reject({"--isolated-test", "accounts.sqlite", "65536"});
        reject({"--isolated-test", "accounts.sqlite", "123x"});
        reject({"--isolated-test", "accounts.sqlite", "0", "extra"});
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
