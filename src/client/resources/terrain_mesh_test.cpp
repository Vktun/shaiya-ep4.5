#include "terrain_mesh.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ep45::client::resources;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Terrain mesh fixture mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid terrain patch accepted");}
void put(std::vector<std::uint8_t>& p,std::uint32_t n,unsigned bytes=4){
    for(unsigned i=0;i<bytes;++i)p.push_back(static_cast<std::uint8_t>(n>>(8*i)));
}
Terrain fixture(std::uint32_t size){
    std::vector<std::uint8_t> p{'F','L','D',0};put(p,size);
    const auto grid=size/2+1;
    for(std::uint32_t x=0;x<grid;++x)for(std::uint32_t z=0;z<grid;++z)
        put(p,x*10+z*20,2);
    p.insert(p.end(),std::size_t(grid)*grid,255);put(p,0);
    return Terrain::decode(p);
}
}
int main(){
    try{
        const auto t=fixture(4);
        const auto mesh=make_terrain_mesh(t,{0,0,2,2});
        check(mesh.vertices.size()==9&&mesh.indices.size()==24);
        check(mesh.indices[0]==0&&mesh.indices[1]==1&&mesh.indices[2]==3);
        check(mesh.vertices[3].position[0]==2&&mesh.vertices[3].position[2]==0);
        check(mesh.vertices[8].position[0]==4&&mesh.vertices[8].position[2]==4&&mesh.vertices[8].uv[0]==1&&mesh.vertices[8].uv[1]==1);
        const auto& n=mesh.vertices[4].normal;
        check(n[0]<0&&n[1]>0&&n[2]<0&&std::abs(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]-1)<0.0001f);
        const auto left=make_terrain_mesh(t,{0,0,1,2}),right=make_terrain_mesh(t,{1,0,1,2});
        check(left.vertices[3].position==right.vertices[0].position&&left.vertices[3].normal==right.vertices[0].normal&&left.vertices[3].uv==right.vertices[0].uv);
        reject([&]{make_terrain_mesh(t,{0,0,0,1});});
        reject([&]{make_terrain_mesh(t,{2,0,1,1});});
        reject([&]{make_terrain_mesh(t,{1,1,2,2});});
        reject([&]{make_terrain_mesh(t,{0xffffffffU,0,1,1});});
        const auto large=fixture(512);
        const auto max=make_terrain_mesh(large,{0,0,255,255});
        check(max.vertices.size()==65536&&max.indices.back()==65535);
        reject([&]{make_terrain_mesh(large,{0,0,256,255});});
        const auto region=make_terrain_region(large,{0,0,256,256});
        check(region.size()==4);
        std::size_t triangles=0;
        for(const auto& tile:region){check(tile.vertices.size()==129*129);triangles+=tile.indices.size()/3;}
        check(triangles==256*256*2);
        check(region[0].vertices.back().position==region[3].vertices.front().position);
        check(region[0].vertices.back().normal==region[3].vertices.front().normal);
        const auto partial=make_terrain_region(large,{1,2,130,129});
        check(partial.size()==4&&partial.back().vertices.size()==6);
        reject([&]{make_terrain_region(large,{0,0,513,1});});
        reject([&]{make_terrain_region(large,{0,0,257,1});});
        std::cout<<"Terrain mesh, patch seams, winding, normals and 16-bit bounds passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
