#include "static_world.hpp"
#include <bit>
#include <iostream>
#include <stdexcept>
using namespace ep45::client::resources;
namespace {
using Bytes=std::vector<std::uint8_t>;
void check(bool ok){if(!ok)throw std::runtime_error("Static world fixture mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid static world accepted");}
void num(Bytes& p,std::uint32_t n,unsigned size=4){for(unsigned i=0;i<size;++i)p.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void real(Bytes& p,float f){num(p,std::bit_cast<std::uint32_t>(f));}
void vec(Bytes& p,Vec3 v){for(float x:v)real(p,x);}
void name(Bytes& p,std::string_view n,bool fixed){
    if(!fixed)num(p,static_cast<unsigned>(n.size()+1));
    auto start=p.size();p.insert(p.end(),n.begin(),n.end());p.resize(start+(fixed?256:n.size()+1));
}
Bytes smod(){
    Bytes p;vec(p,{0,0,0});real(p,2);vec(p,{-1,-1,-1});vec(p,{1,1,1});num(p,1);
    name(p,"wall.tga",false);num(p,3);
    for(Vec3 v:std::array<Vec3,3>{{{0,0,0},{1,0,0},{0,1,0}}}){
        vec(p,v);vec(p,{0,0,1});num(p,0xffffffffU);real(p,0);real(p,0);
    }
    num(p,1);for(unsigned i:{0,1,2})num(p,i,2);
    vec(p,{0,0,0});vec(p,{1,1,1});num(p,1);num(p,3);
    for(Vec3 v:std::array<Vec3,3>{{{0,0,0},{1,0,0},{0,1,0}}})vec(p,v);
    num(p,1);for(unsigned i:{0,1,2})num(p,i,2);return p;
}
}
int main(){
    try{
        auto bytes=smod();const auto m=decode_smod(bytes);
        check(m.surfaces.size()==1&&m.collision.size()==1&&m.surfaces[0].texture_name=="wall.tga");
        check(m.surfaces[0].vertices.size()==3&&m.collision[0].indices.size()==3);
        for(std::size_t i=0;i<bytes.size();++i)reject([&]{decode_smod(std::span(bytes).first(i));});
        bytes.back()=255;reject([&]{decode_smod(bytes);});
        Bytes field{'F','L','D',0};num(field,4);field.resize(field.size()+18);field.insert(field.end(),9,255);num(field,0);
        const auto t=Terrain::decode(field);
        name(field,"water.wtr",true);num(field,1);name(field,"house.smod",true);num(field,1);num(field,0);
        vec(field,{10,20,30});vec(field,{1,0,0});vec(field,{0,1,0});
        for(unsigned i=0;i<6;++i){num(field,0);num(field,0);}
        const auto f=decode_field_objects(field,t);
        check(f.groups[0].assets[0]=="house.smod"&&f.consumed==field.size());
        auto placed=place_preview(m.surfaces[0],f.groups[0].instances[0]);
        check(placed.vertices[1].position==Vec3({10,20,29})&&placed.vertices[1].normal==Vec3({1,0,0}));
        check(m.surfaces[0].vertices[1].position==Vec3({1,0,0}));
        auto bad=f.groups[0].instances[0];bad.up=bad.forward;reject([&]{place_preview(m.surfaces[0],bad);});
        field.pop_back();reject([&]{decode_field_objects(field,t);});
        std::cout<<"SMOD surfaces/collision, WLD object prefix and diagnostic placement passed.\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
