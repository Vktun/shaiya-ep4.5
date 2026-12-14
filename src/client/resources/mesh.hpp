#pragma once
#include <array>
#include <cstdint>
#include <iosfwd>
#include <span>
#include <string>
#include <vector>

namespace ep45::client::resources {
enum class MeshLayout { object_3do, skeletal_3dc, cape_3dc };
struct MeshVertex {
    std::array<float,3> position{},normal{};
    std::array<float,2> uv{};
    float weight=0;
    std::array<std::uint8_t,4> bone_fields{};
};
struct Mesh {
    MeshLayout layout{};
    std::string texture_name; // 3DO name bytes, not an implicit filesystem path
    std::vector<std::array<float,16>> bones; // original matrix element order
    std::vector<MeshVertex> vertices;
    std::vector<std::uint16_t> indices;
};
// Layout must be specified: cape and skeletal 3DC share a version marker.
Mesh decode_mesh(std::span<const std::uint8_t> data,MeshLayout layout);
void write_obj(std::ostream&,const Mesh&);
}
