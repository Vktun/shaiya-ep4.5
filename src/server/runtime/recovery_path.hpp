#pragma once
#include <cstdint>
#include <filesystem>
namespace ep45::runtime {
// The directory must be an existing private, operator-controlled directory.
// Reserve a distinct 0600 file for one selected session; never overwrite or
// automatically replay a previous recovery file.
std::filesystem::path reserve_recovery_path(const std::filesystem::path& directory,
                                             std::uint32_t account, std::uint32_t character);
}
