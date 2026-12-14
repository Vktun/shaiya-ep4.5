#include "terrain_mesh.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace ep45::client::resources {
Mesh make_terrain_mesh(const Terrain& t,TerrainPatch patch){
    const auto grid=t.grid_size();
    if(grid<2||patch.x>=grid-1||patch.z>=grid-1||
       patch.cells_x==0||patch.cells_z==0||patch.cells_x>255||patch.cells_z>255||
       patch.cells_x>grid-1-patch.x||patch.cells_z>grid-1-patch.z)
        throw std::invalid_argument("Invalid terrain patch; use 1..255 cells within map");
    Mesh mesh;
    const auto nx=patch.cells_x+1,nz=patch.cells_z+1;
    mesh.vertices.reserve(std::size_t(nx)*nz);
    mesh.indices.reserve(std::size_t(patch.cells_x)*patch.cells_z*6);
    for(std::uint32_t ix=0;ix<nx;++ix)for(std::uint32_t iz=0;iz<nz;++iz){
        const auto x=patch.x+ix,z=patch.z+iz;
        const auto xl=x==0?x:x-1,xr=std::min(x+1,grid-1);
        const auto zl=z==0?z:z-1,zr=std::min(z+1,grid-1);
        const float dx=(t.height(xr,z)-t.height(xl,z))/(2.0f*float(xr-xl));
        const float dz=(t.height(x,zr)-t.height(x,zl))/(2.0f*float(zr-zl));
        const float scale=1.0f/std::sqrt(1+dx*dx+dz*dz);
        MeshVertex v;
        v.position={2.0f*float(x),t.height(x,z),2.0f*float(z)};
        v.normal={-dx*scale,scale,-dz*scale};
        // Global normalized map UV, not the original layer blending policy.
        v.uv={float(x)/float(grid-1),float(z)/float(grid-1)};
        mesh.vertices.push_back(v);
    }
    for(std::uint32_t x=0;x<patch.cells_x;++x)for(std::uint32_t z=0;z<patch.cells_z;++z){
        const auto a=static_cast<std::uint16_t>(x*nz+z);
        const auto b=static_cast<std::uint16_t>((x+1)*nz+z);
        const auto c=static_cast<std::uint16_t>(x*nz+z+1);
        const auto d=static_cast<std::uint16_t>((x+1)*nz+z+1);
        // Upward winding for an X/Y/Z right-handed diagnostic surface.
        mesh.indices.insert(mesh.indices.end(),{a,c,b,b,c,d});
    }
    return mesh;
}
std::vector<Mesh> make_terrain_region(const Terrain& t,TerrainPatch region){
    const auto grid=t.grid_size();
    if(grid<2||region.x>=grid-1||region.z>=grid-1||!region.cells_x||!region.cells_z||
       region.cells_x>512||region.cells_z>512||
       region.cells_x>grid-1-region.x||region.cells_z>grid-1-region.z)
        throw std::invalid_argument("Invalid terrain preview region; use 1..512 cells within map");
    std::vector<Mesh> result;
    for(std::uint32_t x=0;x<region.cells_x;x+=128)
        for(std::uint32_t z=0;z<region.cells_z;z+=128)
            result.push_back(make_terrain_mesh(t,{region.x+x,region.z+z,
                std::min(128U,region.cells_x-x),std::min(128U,region.cells_z-z)}));
    return result;
}
}
