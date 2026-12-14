#include "account_store.hpp"
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

namespace {
std::string password() {
    const bool tty = isatty(STDIN_FILENO);
    termios old{};
    if (tty) {
        if (tcgetattr(STDIN_FILENO, &old) != 0) throw std::runtime_error("Cannot read terminal settings");
        termios hidden = old;
        hidden.c_lflag &= ~ECHO;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &hidden) != 0) throw std::runtime_error("Cannot hide password");
        std::cerr << "Password: ";
    }
    std::string value;
    const bool ok = static_cast<bool>(std::getline(std::cin, value));
    if (tty) {
        const int restored = tcsetattr(STDIN_FILENO, TCSANOW, &old);
        std::cerr << '\n';
        if (restored != 0) throw std::runtime_error("Cannot restore terminal");
    }
    if (!ok) throw std::runtime_error("Cannot read password");
    return value;
}
}
int main(int argc, char** argv) {
    umask(0077);
    try {
        if (argc < 3) throw std::invalid_argument("Usage: ep45-account <db> init|create|verify|disable|enable [username] [existing-user-uid]");
        ep45::auth::AccountStore store(argv[1]);
        const std::string_view action(argv[2]);
        if (action == "init" && argc == 3) store.initialize();
        else if (action == "create" && argc == 5) {
            std::int32_t uid = 0;
            const std::string_view raw(argv[4]);
            const auto result = std::from_chars(raw.data(), raw.data()+raw.size(), uid);
            if (result.ec != std::errc{} || result.ptr != raw.data()+raw.size() || uid <= 0)
                throw std::invalid_argument("Invalid existing UserUID");
            store.create(argv[3], password(), uid);
        } else if (action == "verify" && argc == 4) {
            const auto result = store.authenticate(argv[3], password());
            std::cout << "Status=" << result.status << " UserUID=" << result.user_uid << '\n';
            return result.status == 0 ? 0 : 1;
        } else if ((action == "enable" || action == "disable") && argc == 4) {
            store.set_enabled(argv[3], action == "enable");
        } else throw std::invalid_argument("Invalid arguments");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 2;
    }
}
