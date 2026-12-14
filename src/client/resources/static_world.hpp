#pragma once
#include "mesh.hpp"
#include "terrain.hpp"
namespace ep45::client::resources {
using Vec3=std::array<float,3>;
struct Box3 {Vec3 lower{},upper{};};
struct StaticModel {
    Vec3 center{};
    float radius=0;
    Box3 view_box{},collision_box{};
    std::vector<Mesh> surfaces,collision;
};
StaticModel decode_smod(std::span<const std::uint8_t>);
struct Placement {
    std::uint32_t asset=0;
    Vec3 position{},forward{},up{};
};
struct ObjectGroup {
    std::vector<std::string> assets;
    std::vector<Placement> instances;
};
struct FieldObjects {
    std::string layout;
    // Building, Shape, Tree, Grass, PrimaryVAni, SecondaryVAni, Dungeon.
    std::array<ObjectGroup,7> groups;
    std::size_t consumed=0;
};
FieldObjects decode_field_objects(std::span<const std::uint8_t>,const Terrain&);
// Diagnostic orthonormal forward/up basis, not verified native transform.
// Retains original vertex winding/UV and does not modify source model.
Mesh place_preview(const Mesh&,const Placement&);
}
