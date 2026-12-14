#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>

namespace ep45::auth {
struct LaunchOptions {
    enum class Mode { login_only, roster };
    Mode mode = Mode::login_only;
    std::filesystem::path accounts;
    std::filesystem::path map_ini;
    std::uint16_t login_port = 30800;
    std::uint8_t database_id = 1;
};
// Arguments exclude the executable name. Roster mode intentionally uses the
// original fixed world endpoint and requires an explicit map configuration.
LaunchOptions parse_launch_options(std::span<const std::string_view> args);
}
