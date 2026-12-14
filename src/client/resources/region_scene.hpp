#pragma once
#include "archive.hpp"
#include "terrain_mesh.hpp"
#include "texture.hpp"
namespace ep45::client::resources {
struct RegionScene {
    std::vector<Mesh> meshes;
    std::vector<Texture> textures;
    std::vector<std::size_t> material_ids;
    std::size_t buildings=0,models=0,terrain_patches=0;
};
// Diagnostic resolver: references are relative to explicitly supplied roots.
// "-" means archive root. No global basename search or silent fallback.
RegionScene load_building_region(Archive&,std::string_view wld,std::string_view ground,
                                 TerrainPatch,std::string_view model_root,std::string_view texture_root);
}
