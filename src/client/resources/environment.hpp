#pragma once
#include "static_world.hpp"
namespace ep45::client::resources {
struct WaterResource {
    float unknown1=0;
    std::uint32_t unknown2=0,unknown3=0;
    std::vector<std::string> textures;
};
WaterResource decode_wtr(std::span<const std::uint8_t>);
struct VertexAnimation {
    Vec3 center{};
    float radius=0;
    Box3 bounds{},secondary_bounds{};
    std::uint32_t frames=0,selected_frame=0,unknown1=0,unknown2=0;
    std::vector<Mesh> surfaces;
};
// Validate the entire file, retain only the requested frame.
VertexAnimation decode_vani_frame(std::span<const std::uint8_t>,std::uint32_t frame);
}
