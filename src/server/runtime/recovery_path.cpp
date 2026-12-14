#include "recovery_path.hpp"
#include <cerrno>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdlib>

namespace ep45::runtime {
std::filesystem::path reserve_recovery_path(const std::filesystem::path& directory,
                                             std::uint32_t account, std::uint32_t character) {
    if (!directory.is_absolute() || !account || !character)
        throw std::invalid_argument("Recovery requires an absolute private directory and character identity");
    struct stat info {};
    if (::lstat(directory.c_str(), &info) != 0)
        throw std::system_error(errno, std::generic_category(), "Recovery directory");
    if (!S_ISDIR(info.st_mode) || info.st_uid != ::geteuid() || (info.st_mode & 0077))
        throw std::invalid_argument("Recovery directory must be owned by the service and private");
    auto pattern = (directory / ("account-" + std::to_string(account) +
        "-character-" + std::to_string(character) + "-XXXXXX")).string();
    std::vector<char> name(pattern.begin(), pattern.end());
    name.push_back('\0');
    const int fd = ::mkstemp(name.data());
    if (fd < 0) throw std::system_error(errno, std::generic_category(), "Reserve recovery file");
    if (::fchmod(fd, S_IRUSR | S_IWUSR) != 0) {
        const int error = errno;
        ::close(fd); ::unlink(name.data());
        throw std::system_error(error, std::generic_category(), "Protect recovery file");
    }
    if (::close(fd) != 0) {
        const int error = errno;
        ::unlink(name.data());
        throw std::system_error(error, std::generic_category(), "Close recovery file");
    }
    return std::filesystem::path(name.data());
}
}
