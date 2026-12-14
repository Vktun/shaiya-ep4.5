#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace ep45::client::resources {
struct TerrainLayer {
    std::string texture,walk_sound;
    float tile_size=0;
};
class Terrain {
public:
    static Terrain decode(std::span<const std::uint8_t>);
    std::uint32_t map_size()const noexcept{return size_;}
    std::uint32_t grid_size()const noexcept{return grid_;}
    std::size_t consumed_bytes()const noexcept{return consumed_;}
    const std::vector<TerrainLayer>& layers()const noexcept{return layers_;}
    std::int16_t raw_height(std::uint32_t x,std::uint32_t z)const;
    float height(std::uint32_t x,std::uint32_t z)const;
    std::uint8_t texture_index(std::uint32_t x,std::uint32_t z)const;
    // Diagnostic bilinear preview, not a native collision calculation.
    float preview_height(float x,float z)const;
private:
    std::size_t index(std::uint32_t x,std::uint32_t z)const;
    std::uint32_t size_=0,grid_=0;
    std::size_t consumed_=0;
    std::vector<std::int16_t> heights_;
    std::vector<std::uint8_t> textures_;
    std::vector<TerrainLayer> layers_;
};
}
