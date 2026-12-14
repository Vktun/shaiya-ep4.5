#include "terrain_material.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
namespace ep45::client::resources {
namespace {
constexpr unsigned pixels_per_cell=4,tile_cells=8;
void validate(const Terrain& t,TerrainPatch r){
    const auto n=t.grid_size();
    if(n<2||r.x>=n-1||r.z>=n-1||!r.cells_x||!r.cells_z||
       r.cells_x>512||r.cells_z>512||r.cells_x>n-1-r.x||r.cells_z>n-1-r.z)
        throw std::invalid_argument("Invalid terrain material region");
}
struct Layer {const Texture* tex=nullptr;double tile_size=0;};
const std::uint8_t* sample(const Layer& l,double x,double z){
    // Repeat in global world coordinates. This is a diagnostic interpretation
    // of tile_size; the original game's UV convention remains unverified.
    const double u=x/l.tile_size,v=z/l.tile_size;
    const auto px=std::min(l.tex->width-1,static_cast<std::uint32_t>((u-std::floor(u))*l.tex->width));
    const auto py=std::min(l.tex->height-1,static_cast<std::uint32_t>((v-std::floor(v))*l.tex->height));
    return l.tex->rgba.data()+(std::size_t(py)*l.tex->width+px)*4;
}
}
Texture bake_terrain_material(const Terrain& terrain,TerrainPatch region,const LayerSource& source){
    validate(terrain,region);
    if(!source)throw std::invalid_argument("Missing terrain material provider");
    std::array<Layer,256> layers{};
    auto load=[&](std::uint8_t index)->const Layer&{
        auto& l=layers[index];if(l.tex)return l;
        const double size=index==255?16.0:terrain.layers().at(index).tile_size;
        if(!std::isfinite(size)||size<0.0001||size>1000000)
            throw std::runtime_error("Unsupported terrain tile size for preview");
        const auto& tex=source(index);
        if(!tex.width||!tex.height||tex.width>4096||tex.height>4096||
           std::uint64_t(tex.width)*tex.height*4!=tex.rgba.size())
            throw std::runtime_error("Invalid terrain material texture");
        l={&tex,size};return l;
    };
    Texture result;result.width=region.cells_x*pixels_per_cell;result.height=region.cells_z*pixels_per_cell;
    result.mips=1;result.format=TextureFormat::rgba8;
    result.rgba.resize(std::size_t(result.width)*result.height*4);
    const auto end=terrain.grid_size()-1;
    // The reference editor samples four corners per eight grid cells. Here
    // bilinear weights and nearest periodic sampling are explicit preview rules.
    for(std::uint32_t pz=0;pz<result.height;++pz){
        const double z=region.z+(pz+0.5)/pixels_per_cell;
        const auto z0=static_cast<std::uint32_t>(z)/tile_cells*tile_cells,z1=std::min(z0+tile_cells,end);
        const double fz=(z-z0)/(z1-z0);
        for(std::uint32_t px=0;px<result.width;++px){
            const double x=region.x+(px+0.5)/pixels_per_cell;
            const auto x0=static_cast<std::uint32_t>(x)/tile_cells*tile_cells,x1=std::min(x0+tile_cells,end);
            const double fx=(x-x0)/(x1-x0);
            const std::array<double,4> weights{(1-fx)*(1-fz),fx*(1-fz),(1-fx)*fz,fx*fz};
            const std::array<std::uint8_t,4> ids{terrain.texture_index(x0,z0),terrain.texture_index(x1,z0),
                                                terrain.texture_index(x0,z1),terrain.texture_index(x1,z1)};
            std::array<double,4> accum{};
            // Reuse samples for repeated corner IDs without changing the
            // order of weighted accumulation (preserves rounding behavior).
            std::array<const std::uint8_t*,4> pixels{};
            for(unsigned i=0;i<4;++i){
                for(unsigned j=0;j<i;++j)
                    if(ids[j]==ids[i]){pixels[i]=pixels[j];break;}
                if(!pixels[i])pixels[i]=sample(load(ids[i]),2*x,2*z);
                for(unsigned c=0;c<4;++c)accum[c]+=weights[i]*pixels[i][c];
            }
            const auto offset=(std::size_t(pz)*result.width+px)*4;
            for(unsigned c=0;c<4;++c)result.rgba[offset+c]=static_cast<std::uint8_t>(std::clamp(std::lround(accum[c]),0L,255L));
        }
    }
    return result;
}
void set_region_uv(Mesh& mesh,TerrainPatch r){
    if(!r.cells_x||!r.cells_z)throw std::invalid_argument("Empty UV region");
    for(auto& v:mesh.vertices){
        v.uv={float((double(v.position[0])*0.5-r.x)/r.cells_x),float((double(v.position[2])*0.5-r.z)/r.cells_z)};
    }
}
}
