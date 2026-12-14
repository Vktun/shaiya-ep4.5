#pragma once
#include <cstdint>
#include <span>
#include <vector>
namespace ep45::client::resources {
enum class TextureFormat { bc1,bc2,bc3,bgra8,rgba8 };
struct Texture {
    std::uint32_t width=0,height=0,mips=0;
    TextureFormat format{};
    std::vector<std::uint8_t> rgba; // top mip, row-major RGBA8
};
Texture decode_dds(std::span<const std::uint8_t>);
Texture decode_tga(std::span<const std::uint8_t>);
const char* format_name(TextureFormat) noexcept;
}
