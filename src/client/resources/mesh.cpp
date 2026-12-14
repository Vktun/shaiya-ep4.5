#include "mesh.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <ostream>
#include <stdexcept>

namespace ep45::client::resources {
namespace {
using Bytes=std::span<const std::uint8_t>;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
class Cursor {
public:
    explicit Cursor(Bytes input):rest_(input){}
    Bytes take(std::size_t n){
        require(n<=rest_.size(),"Truncated mesh data");
        const auto b=rest_.first(n);rest_=rest_.subspan(n);return b;
    }
    std::uint32_t le(unsigned n){
        std::uint32_t result=0;auto b=take(n);
        for(unsigned i=0;i<n;++i)result|=std::uint32_t(b[i])<<(i*8);
        return result;
    }
    float real(){
        static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
        float x=std::bit_cast<float>(le(4));
        require(std::isfinite(x),"Nonfinite mesh float");return x;
    }
    template<std::size_t N> std::array<float,N> reals(){
        std::array<float,N> result{};for(auto& value:result)value=real();return result;
    }
    std::uint32_t count(std::uint32_t maximum,std::size_t record_width){
        const auto n=le(4);
        require(n<=maximum&&n<=rest_.size()/record_width,"Mesh count exceeds bounds or remaining bytes");
        return n;
    }
    std::string name(){
        auto size=le(4);
        require(size<=1024,"Mesh texture name too long");
        auto b=take(size);if(!b.empty()&&b.back()==0)b=b.first(b.size()-1);
        require(std::find(b.begin(),b.end(),0)==b.end(),"Embedded NUL in mesh texture name");
        return std::string(b.begin(),b.end());
    }
    bool empty()const{return rest_.empty();}
private:
    Bytes rest_;
};
}
Mesh decode_mesh(Bytes data,MeshLayout layout){
    require(layout==MeshLayout::object_3do||layout==MeshLayout::skeletal_3dc||layout==MeshLayout::cape_3dc,"Unknown mesh layout");
    Cursor r(data);Mesh mesh;mesh.layout=layout;
    const bool object=layout==MeshLayout::object_3do;
    if(object)mesh.texture_name=r.name();
    else{
        require(r.le(4)==0,"Unsupported 3DC version; only legacy version 0 accepted");
        if(layout==MeshLayout::skeletal_3dc){
            const auto count=r.count(4096,64);
            mesh.bones.reserve(count);
            for(std::uint32_t i=0;i<count;++i)mesh.bones.push_back(r.reals<16>());
        }
    }
    const auto vertices=r.count(65536,object?32:40);
    mesh.vertices.reserve(vertices);
    for(std::uint32_t i=0;i<vertices;++i){
        MeshVertex v;v.position=r.reals<3>();
        if(!object){
            v.weight=r.real();
            require(v.weight>=0&&v.weight<=1,"Mesh weight outside unit interval");
            for(auto& value:v.bone_fields)value=static_cast<std::uint8_t>(r.le(1));
            // Do not interpret the third group or the unknown byte. A palette
            // mapping for each original model has not yet been verified.
        }
        v.normal=r.reals<3>();v.uv=r.reals<2>();mesh.vertices.push_back(v);
    }
    const auto faces=r.count(1000000,6);
    mesh.indices.reserve(std::size_t(faces)*3);
    for(std::uint32_t i=0;i<faces;++i)for(unsigned j=0;j<3;++j){
        const auto index=r.le(2);
        require(index<vertices,"Mesh triangle index outside vertex array");
        mesh.indices.push_back(static_cast<std::uint16_t>(index));
    }
    require(r.empty(),"Unexpected mesh trailing bytes or wrong layout");
    return mesh;
}
void write_obj(std::ostream& out,const Mesh& mesh){
    // Diagnostic geometry export; no material guesses, axis conversion,
    // UV flip, skeleton or animation conversion.
    out.imbue(std::locale::classic());
    out<<std::setprecision(std::numeric_limits<float>::max_digits10);
    out<<"# EP45 diagnostic geometry; original coordinates and winding\n";
    for(const auto& v:mesh.vertices)out<<"v "<<v.position[0]<<' '<<v.position[1]<<' '<<v.position[2]<<'\n';
    for(const auto& v:mesh.vertices)out<<"vt "<<v.uv[0]<<' '<<v.uv[1]<<'\n';
    for(const auto& v:mesh.vertices)out<<"vn "<<v.normal[0]<<' '<<v.normal[1]<<' '<<v.normal[2]<<'\n';
    require(mesh.indices.size()%3==0,"Invalid mesh index count");
    for(std::size_t i=0;i<mesh.indices.size();i+=3){
        out<<"f";
        for(unsigned j=0;j<3;++j){
            require(mesh.indices[i+j]<mesh.vertices.size(),"Invalid mesh export index");
            const auto index=unsigned(mesh.indices[i+j])+1;out<<' '<<index<<'/'<<index<<'/'<<index;
        }
        out<<'\n';
    }
    require(bool(out),"Mesh export failed");
}
}
