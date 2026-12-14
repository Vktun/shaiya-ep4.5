#include "launch_options.hpp"
#include <charconv>
#include <stdexcept>

namespace ep45::auth {
namespace {
unsigned number(std::string_view text, unsigned min, unsigned max) {
    unsigned value = 0;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), value);
    if (r.ec != std::errc{} || r.ptr != text.data() + text.size() || value < min || value > max)
        throw std::invalid_argument("Invalid numeric launch option");
    return value;
}
}
LaunchOptions parse_launch_options(std::span<const std::string_view> args) {
    if (args.size() < 2 || args[1].empty())
        throw std::invalid_argument("Missing mode or account database");
    LaunchOptions result;
    result.accounts = args[1];
    if (args[0] == "--isolated-test" && args.size() <= 3) {
        if (args.size() == 3) result.login_port = static_cast<std::uint16_t>(number(args[2], 0, 65535));
        return result;
    }
    if (args[0] == "--isolated-roster" && (args.size() == 3 || args.size() == 4) && !args[2].empty()) {
        result.mode = LaunchOptions::Mode::roster;
        result.map_ini = args[2];
        if (args.size() == 4) result.database_id = static_cast<std::uint8_t>(number(args[3], 1, 255));
        return result;
    }
    throw std::invalid_argument("Invalid isolated launch mode or arguments");
}
}
