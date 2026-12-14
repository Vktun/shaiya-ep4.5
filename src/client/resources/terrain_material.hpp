#pragma once
#include "terrain_mesh.hpp"
#include "texture.hpp"
#include <functional>
namespace ep45::client::resources {
// Diagnostic four-corner blending; not a verified native shader or tile UV rule.
// Loader returns a stable texture reference for the layer index (255=fallback).
using LayerSource=std::function<const Texture&(std::uint8_t)>;
Texture bake_terrain_material(const Terrain&,TerrainPatch,const LayerSource&);
void set_region_uv(Mesh&,TerrainPatch);
}
