#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ep45::client::resources {
struct Asset {
    std::string path;
    std::uint64_t offset;
    std::uint32_t size,version;
};
// Plain SAH + SAF pair, mounted read-only. Paths are archive-relative byte
// names with ASCII case folding; legacy non-ASCII encoding is not inferred.
class Archive {
public:
    Archive(const std::filesystem::path& sah,const std::filesystem::path& saf);
    Archive(const Archive&)=delete;
    Archive& operator=(const Archive&)=delete;
    std::uint32_t version() const noexcept {return version_;}
    std::uint64_t data_size() const noexcept {return data_size_;}
    const std::map<std::string,Asset>& assets() const noexcept {return assets_;}
    const Asset& find(std::string_view name) const;
    // Bounded allocation; the caller never supplies unchecked physical offsets.
    std::vector<std::uint8_t> read(std::string_view name,std::size_t max_bytes=64*1024*1024);
private:
    std::ifstream data_;
    std::uint64_t data_size_=0;
    std::uint32_t version_=0;
    std::map<std::string,Asset> assets_;
};
}
