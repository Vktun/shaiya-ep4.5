#include "camera.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace ep45::client::render {
void OrbitCamera::rotate(double yaw,double pitch){
    if(!std::isfinite(yaw)||!std::isfinite(pitch))throw std::invalid_argument("Invalid camera rotation");
    yaw_=std::remainder(yaw_+std::remainder(yaw,6.283185307179586),6.283185307179586);
    pitch_=std::clamp(pitch_+std::clamp(pitch,-3.0,3.0),-1.5,1.5);
}
void OrbitCamera::zoom(int steps){scale_=std::clamp(scale_*std::pow(1.15,std::clamp(steps,-32,32)),0.2,4.0);}
void OrbitCamera::reset() noexcept{yaw_=pitch_=0;scale_=1;}
std::vector<ProjectedVertex> OrbitCamera::project(const resources::Mesh& mesh,std::uint32_t width,std::uint32_t height)const{
    if(mesh.vertices.empty()||mesh.indices.empty()||!width||!height)throw std::invalid_argument("Empty mesh or viewport");
    std::array<double,3> lo{},hi{};
    for(unsigned j=0;j<3;++j)lo[j]=hi[j]=mesh.vertices.front().position[j];
    for(const auto& v:mesh.vertices)for(unsigned j=0;j<3;++j){
        if(!std::isfinite(v.position[j]))throw std::invalid_argument("Invalid vertex position");
        lo[j]=std::min(lo[j],double(v.position[j]));hi[j]=std::max(hi[j],double(v.position[j]));
    }
    std::array<double,3> center{};for(unsigned j=0;j<3;++j)center[j]=(lo[j]+hi[j])/2;
    const double radius=0.5*std::hypot(hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]);
    if(radius<=0)throw std::invalid_argument("Degenerate mesh bounds");
    const double aspect=double(width)/height;
    const double sx=0.85*scale_/std::max(1.0,aspect),sy=0.85*scale_*std::min(1.0,aspect);
    const double cy=std::cos(yaw_),syaw=std::sin(yaw_),cp=std::cos(pitch_),sp=std::sin(pitch_);
    std::vector<ProjectedVertex> out;out.reserve(mesh.vertices.size());
    for(const auto& v:mesh.vertices){
        const double x=(v.position[0]-center[0])/radius,y=(v.position[1]-center[1])/radius,z=(v.position[2]-center[2])/radius;
        const double rx=cy*x+syaw*z,rz=-syaw*x+cy*z;
        const double ry=cp*y-sp*rz,depth=sp*y+cp*rz;
        out.push_back({float(rx*sx),float(ry*sy),float(0.5+depth*0.45),v.uv[0],v.uv[1]});
    }
    return out;
}
}
