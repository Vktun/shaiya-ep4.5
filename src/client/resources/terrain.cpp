#include "terrain.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace ep45::client::resources {
namespace {
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Reader {
    std::span<const std::uint8_t> bytes;
    std::size_t pos=0;
    auto take(std::size_t n){
        check(n<=bytes.size()-pos,"Truncated WLD terrain");
        auto result=bytes.subspan(pos,n);pos+=n;return result;
    }
    std::uint32_t u32(){
        auto p=take(4);
        return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|
               (std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);
    }
    std::string name(){
        auto p=take(256);auto end=std::find(p.begin(),p.end(),0);
        check(end!=p.end(),"Unterminated WLD layer name");
        return {p.begin(),end};
    }
};
}
Terrain Terrain::decode(std::span<const std::uint8_t> bytes){
    Reader r{bytes};const auto tag=r.take(4);
    check(tag[0]=='F'&&tag[1]=='L'&&tag[2]=='D'&&tag[3]==0,
          "Only FLD WLD terrain supported (not DUN or unknown format)");
    Terrain t;t.size_=r.u32();
    check(t.size_>=2&&t.size_<=8192&&t.size_%2==0,"Unsupported WLD map size");
    t.grid_=t.size_/2+1;
    const auto n=std::size_t(t.grid_)*t.grid_;
    const auto heights=r.take(n*2),textures=r.take(n);
    t.heights_.reserve(n);
    for(std::size_t i=0;i<n;++i){
        const auto raw=static_cast<std::uint16_t>(unsigned(heights[i*2])|(unsigned(heights[i*2+1])<<8));
        t.heights_.push_back(std::bit_cast<std::int16_t>(raw));
    }
    t.textures_.assign(textures.begin(),textures.end());
    const auto count=r.u32();
    check(count<=256&&count<=((bytes.size()-r.pos)/516),"Invalid WLD terrain layer count");
    t.layers_.reserve(count);
    for(std::uint32_t i=0;i<count;++i){
        TerrainLayer layer;layer.texture=r.name();layer.tile_size=std::bit_cast<float>(r.u32());layer.walk_sound=r.name();
        check(std::isfinite(layer.tile_size),"Nonfinite WLD texture tile size");
        t.layers_.push_back(std::move(layer));
    }
    for(auto v:t.textures_)check(v==255||v<count,"Terrain layer index out of range");
    t.consumed_=r.pos;return t;
}
std::size_t Terrain::index(std::uint32_t x,std::uint32_t z)const{
    check(x<grid_&&z<grid_,"Terrain grid coordinate out of range");
    return std::size_t(x)*grid_+z;
}
std::int16_t Terrain::raw_height(std::uint32_t x,std::uint32_t z)const{return heights_.at(index(x,z));}
float Terrain::height(std::uint32_t x,std::uint32_t z)const{
    return float(raw_height(x,z))*0.015f-200.0f;
}
std::uint8_t Terrain::texture_index(std::uint32_t x,std::uint32_t z)const{return textures_.at(index(x,z));}
float Terrain::preview_height(float x,float z)const{
    check(grid_>0&&std::isfinite(x)&&std::isfinite(z)&&x>=0&&z>=0&&x<=size_&&z<=size_,
          "Terrain preview position outside map");
    const float gx=x*0.5f,gz=z*0.5f;
    const auto x0=static_cast<std::uint32_t>(gx),z0=static_cast<std::uint32_t>(gz);
    const auto x1=std::min(x0+1,grid_-1),z1=std::min(z0+1,grid_-1);
    const float fx=gx-float(x0),fz=gz-float(z0);
    const auto a=std::lerp(height(x0,z0),height(x1,z0),fx);
    const auto b=std::lerp(height(x0,z1),height(x1,z1),fx);
    return std::lerp(a,b,fz);
}
}
