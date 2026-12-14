#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace ep45::client::resources {
bool has_seed_header(std::span<const std::uint8_t>) noexcept;
struct MonsterRecord {
    std::string name; // original bytes, no encoding assumption
    std::int16_t model=0,level=0;
    std::uint8_t ai=0,size=0,element=0;
    std::int32_t hp=0;
};
std::vector<MonsterRecord> read_plain_monsters(std::span<const std::uint8_t>);
}
