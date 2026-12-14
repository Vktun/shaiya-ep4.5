#pragma once
#include "terrain.hpp"
#include "mesh.hpp"
namespace ep45::client::resources {
// Grid indices, not world coordinates. A patch has cells_x+1 by cells_z+1
// vertices. The diagonal and UV mapping are diagnostic, not native terrain
// material or collision rules.
struct TerrainPatch {
    std::uint32_t x,z,cells_x,cells_z;
};
Mesh make_terrain_mesh(const Terrain&,TerrainPatch);
// A bounded preview region subdivided into 128-cell tiles with shared edges.
std::vector<Mesh> make_terrain_region(const Terrain&,TerrainPatch);
}
