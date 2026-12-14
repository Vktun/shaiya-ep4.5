#pragma once
#include "archive.hpp"
#include "terrain_mesh.hpp"
#include "texture.hpp"
namespace ep45::client::resources {
struct TerrainMaterials {
    // Index 255 is unassigned; unused entries also carry no_texture.
    static constexpr std::size_t no_texture=static_cast<std::size_t>(-1);
    std::vector<Texture> textures;
    std::vector<std::string> paths;
    std::vector<std::size_t> layer_texture_ids;
};
TerrainMaterials load_terrain_materials(Archive&,const Terrain&,std::string_view texture_root);
struct RegionScene {
    std::vector<Mesh> meshes;
    std::vector<Texture> textures;
    std::vector<std::size_t> material_ids;
    std::size_t buildings=0,models=0,terrain_patches=0;
};
// Diagnostic resolver: references are relative to explicitly supplied roots.
// "-" means archive root. No global basename search or silent fallback.
struct LayeredGround {Texture image;std::size_t source_textures=0;};
LayeredGround load_layered_ground(Archive&,const Terrain&,TerrainPatch,std::string_view fallback,std::string_view terrain_root);
RegionScene load_building_region(Archive&,std::string_view wld,std::string_view ground,
                                 TerrainPatch,std::string_view model_root,std::string_view texture_root,std::string_view terrain_root={});
}
