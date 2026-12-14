#include "terrain.hpp"
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
using ep45::client::resources::Terrain;
namespace {
using Bytes=std::vector<std::uint8_t>;
void check(bool ok){if(!ok)throw std::runtime_error("WLD fixture mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid WLD accepted");}
void put(Bytes& p,std::uint32_t n,unsigned count=4){for(unsigned i=0;i<count;++i)p.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void name(Bytes& p,std::string_view s){const auto start=p.size();p.insert(p.end(),s.begin(),s.end());p.resize(start+256);}
Bytes fixture(){
    Bytes p{'F','L','D',0};put(p,4);
    for(auto h:{0,100,200,300,400,500,600,700,-100})put(p,static_cast<std::uint16_t>(h),2);
    for(unsigned i=0;i<9;++i)p.push_back(i==8?255:0);
    put(p,1);name(p,"test.tga");put(p,std::bit_cast<std::uint32_t>(4.0f));name(p,"walk.wav");
    return p;
}
bool near(float a,float b){return std::abs(a-b)<0.001f;}
}
int main(){
    try{
        auto p=fixture();const auto end=p.size();p.push_back(77);
        const auto t=Terrain::decode(p);
        check(t.map_size()==4&&t.grid_size()==3&&t.consumed_bytes()==end&&t.layers().size()==1);
        check(t.raw_height(1,0)==300&&t.raw_height(0,1)==100&&t.raw_height(2,2)==-100);
        check(near(t.height(2,2),-201.5f)&&near(t.preview_height(1,1),-197.0f)&&near(t.preview_height(4,4),-201.5f));
        check(t.texture_index(2,2)==255&&t.layers()[0].texture=="test.tga"&&t.layers()[0].tile_size==4);
        reject([&]{t.preview_height(-1,0);});reject([&]{t.preview_height(4.1f,0);});
        reject([&]{t.preview_height(std::numeric_limits<float>::quiet_NaN(),0);});
        reject([&]{t.raw_height(3,0);});
        for(std::size_t n=0;n<end;++n)reject([&]{Terrain::decode(std::span(p).first(n));});
        auto bad=p;bad[0]='D';reject([&]{Terrain::decode(bad);});
        bad=p;bad[4]=3;reject([&]{Terrain::decode(bad);});
        bad=p;bad[26]=2;reject([&]{Terrain::decode(bad);});
        std::cout<<"WLD terrain prefix, axis, signed height, preview and bounds passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
