#include "environment.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
namespace ep45::client::resources {
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Reader {
    std::span<const std::uint8_t> rest;
    auto take(std::size_t n){
        require(n<=rest.size(),"Truncated environment resource");
        auto b=rest.first(n);rest=rest.subspan(n);return b;
    }
    std::uint32_t num(unsigned n){
        auto bytes=take(n);std::uint32_t result=0;
        for(unsigned i=0;i<n;++i)result|=std::uint32_t(bytes[i])<<(8*i);
        return result;
    }
    float real(){auto x=std::bit_cast<float>(num(4));require(std::isfinite(x),"Nonfinite environment float");return x;}
    Vec3 vec(){return {real(),real(),real()};}
    Box3 box(){return {vec(),vec()};}
    std::uint32_t count(unsigned maximum,std::size_t width){
        auto n=num(4);require(n<=maximum&&n<=rest.size()/width,"Invalid environment record count");return n;
    }
    std::string name(bool fixed){
        auto n=fixed?256U:num(4);require(n<=1024,"Environment name too long");
        auto b=take(n);auto end=std::find(b.begin(),b.end(),0);
        if(fixed)require(end!=b.end(),"Unterminated environment name");
        else require(end==b.end()||end+1==b.end(),"Embedded NUL in environment name");
        return {b.begin(),end};
    }
};
}
WaterResource decode_wtr(std::span<const std::uint8_t> data){
    Reader r{data};WaterResource w;
    w.unknown1=r.real();w.unknown2=r.num(4);w.unknown3=r.num(4);
    auto n=r.count(4096,256);w.textures.reserve(n);
    for(unsigned i=0;i<n;++i)w.textures.push_back(r.name(true));
    require(r.rest.empty(),"Unexpected WTR trailer");return w;
}
VertexAnimation decode_vani_frame(std::span<const std::uint8_t> data,std::uint32_t frame){
    require(data.size()<=64ULL*1024*1024,"VAni resource too large");
    Reader r{data};VertexAnimation out;
    out.center=r.vec();out.radius=r.real();require(out.radius>=0,"Negative VAni radius");out.bounds=r.box();
    const auto meshes=r.count(256,12);out.frames=r.num(4);out.unknown1=r.num(4);
    require(out.frames>=1&&out.frames<=4096&&frame<out.frames,"Invalid VAni frame");
    out.selected_frame=frame;
    std::uint64_t total_vertices=0,total_indices=0;
    for(unsigned i=0;i<meshes;++i){
        Mesh m;m.texture_name=r.name(false);
        const auto faces=r.count(1000000,6);
        total_indices+=std::uint64_t(faces)*3;require(total_indices<=3000000,"VAni index budget exceeded");
        m.indices.reserve(std::size_t(faces)*3);
        for(unsigned j=0;j<faces;++j)for(unsigned k=0;k<3;++k)m.indices.push_back(static_cast<std::uint16_t>(r.num(2)));
        const auto vertices=r.count(65536,std::size_t(out.frames)*36);
        total_vertices+=vertices;require(total_vertices<=500000,"VAni vertex budget exceeded");
        for(auto index:m.indices)require(index<vertices,"VAni triangle index out of range");
        m.vertices.reserve(vertices);
        for(unsigned f=0;f<out.frames;++f)for(unsigned j=0;j<vertices;++j){
            MeshVertex v;v.position=r.vec();v.normal=r.vec();
            require(r.num(4)==0xffffffffU,"Unsupported VAni bone field");
            v.uv={r.real(),r.real()};
            if(f==frame)m.vertices.push_back(v);
        }
        out.surfaces.push_back(std::move(m));
    }
    out.secondary_bounds=r.box();out.unknown2=r.num(4);
    require(r.rest.empty(),"Unexpected VAni trailer");return out;
}
}
