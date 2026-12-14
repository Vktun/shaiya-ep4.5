#include "static_world.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace ep45::client::resources {
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Cursor {
    std::span<const std::uint8_t> rest;
    auto take(std::size_t n){require(n<=rest.size(),"Truncated static world resource");auto p=rest.first(n);rest=rest.subspan(n);return p;}
    std::uint32_t num(unsigned n){auto p=take(n);std::uint32_t v=0;for(unsigned i=0;i<n;++i)v|=std::uint32_t(p[i])<<(8*i);return v;}
    float real(){const float v=std::bit_cast<float>(num(4));require(std::isfinite(v),"Nonfinite static world value");return v;}
    Vec3 vec(){return {real(),real(),real()};}
    Box3 box(){return {vec(),vec()};}
    std::uint32_t count(unsigned limit,unsigned width){
        const auto n=num(4);require(n<=limit&&n<=rest.size()/width,"Static world count exceeds bounds");return n;
    }
    std::string name(bool fixed){
        const auto n=fixed?256U:num(4);
        require(n<=1024,"Static world name exceeds bounds");
        auto p=take(n);auto end=std::find(p.begin(),p.end(),0);
        if(fixed)require(end!=p.end(),"Unterminated fixed name");
        else require(end==p.end()||end+1==p.end(),"Embedded NUL in name");
        return {p.begin(),end};
    }
};
Mesh surface(Cursor& r,bool collision){
    Mesh m;
    if(!collision)m.texture_name=r.name(false);
    const auto n=r.count(65536,collision?12:36);
    m.vertices.reserve(n);
    for(unsigned i=0;i<n;++i){
        MeshVertex v;v.position=r.vec();
        if(!collision){v.normal=r.vec();require(r.num(4)==0xffffffffU,"Unsupported SMOD bone field");v.uv={r.real(),r.real()};}
        m.vertices.push_back(v);
    }
    const auto faces=r.count(1000000,6);
    m.indices.reserve(std::size_t(faces)*3);
    for(unsigned i=0;i<faces;++i)for(unsigned j=0;j<3;++j){
        auto index=r.num(2);require(index<n,"SMOD triangle index out of range");m.indices.push_back(static_cast<std::uint16_t>(index));
    }
    return m;
}
using D3=std::array<double,3>;
D3 normalized(Vec3 v){
    const double length=std::hypot(double(v[0]),double(v[1]),double(v[2]));
    require(std::isfinite(length)&&length>1e-8,"Degenerate placement basis");
    return {v[0]/length,v[1]/length,v[2]/length};
}
D3 cross(D3 a,D3 b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
}
StaticModel decode_smod(std::span<const std::uint8_t> data){
    require(data.size()<=64ULL*1024*1024,"SMOD exceeds byte budget");
    Cursor r{data};StaticModel out;out.center=r.vec();out.radius=r.real();
    require(out.radius>=0,"Negative SMOD radius");
    out.view_box=r.box();
    const auto n=r.count(256,12);
    for(unsigned i=0;i<n;++i)out.surfaces.push_back(surface(r,false));
    out.collision_box=r.box();
    const auto c=r.count(256,8);
    for(unsigned i=0;i<c;++i)out.collision.push_back(surface(r,true));
    require(r.rest.empty(),"Unexpected SMOD trailer");return out;
}
FieldObjects decode_field_objects(std::span<const std::uint8_t> data,const Terrain& terrain){
    require(terrain.consumed_bytes()>=12&&terrain.consumed_bytes()<=data.size(),"Invalid terrain prefix");
    Cursor r{data.subspan(terrain.consumed_bytes())};FieldObjects out;out.layout=r.name(true);
    for(auto& group:out.groups){
        const auto n=r.count(16384,256);
        group.assets.reserve(n);
        for(unsigned i=0;i<n;++i)group.assets.push_back(r.name(true));
        const auto count=r.count(200000,40);
        group.instances.reserve(count);
        for(unsigned i=0;i<count;++i){
            Placement p;p.asset=r.num(4);
            require(p.asset<group.assets.size(),"WLD object asset index out of range");
            p.position=r.vec();p.forward=r.vec();p.up=r.vec();group.instances.push_back(p);
        }
    }
    out.consumed=data.size()-r.rest.size();return out;
}
Mesh place_preview(const Mesh& mesh,const Placement& p){
    const auto f=normalized(p.forward),u=normalized(p.up);
    const double dot=f[0]*u[0]+f[1]*u[1]+f[2]*u[2];
    require(std::abs(dot)<0.001,"Nonorthogonal placement basis unsupported");
    const auto right=cross(u,f);
    auto transform=[&](Vec3 v,bool translate){
        Vec3 out{};
        for(unsigned j=0;j<3;++j){
            const double x=right[j]*v[0]+u[j]*v[1]+f[j]*v[2]+(translate?p.position[j]:0);
            require(std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max(),"Placement transform overflow");
            out[j]=static_cast<float>(x);
        }
        return out;
    };
    auto result=mesh;
    for(auto& v:result.vertices){v.position=transform(v.position,true);v.normal=transform(v.normal,false);}
    return result;
}
}
