#include "camera.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace ep45::client;
namespace {
void check(bool v){if(!v)throw std::runtime_error("Camera projection fixture mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid camera input accepted");}
}
int main(){
    try{
        resources::Mesh mesh;mesh.vertices.resize(3);mesh.vertices[0].position={-1,-1,0};
        mesh.vertices[1].position={1,-1,0};mesh.vertices[2].position={0,1,0};mesh.indices={0,1,2};
        render::OrbitCamera c;
        const auto initial=c.project(mesh,100,100);
        const auto wide=c.project(mesh,200,100);
        check(std::abs(wide[0].x*2-initial[0].x)<1e-6&&wide[0].y==initial[0].y);
        c.rotate(1.0,0.2);const auto rotated=c.project(mesh,100,100);
        check(rotated[0].x!=initial[0].x&&rotated[0].z!=initial[0].z);
        c.zoom(4);const auto zoomed=c.project(mesh,100,100);check(std::abs(zoomed[0].x)>std::abs(rotated[0].x));
        c.reset();check(c.project(mesh,100,100)[0].x==initial[0].x);
        reject([&]{c.project(mesh,0,100);});reject([&]{c.rotate(std::numeric_limits<double>::infinity(),0);});
        check(mesh.vertices[0].position[0]==-1);
        auto other=mesh;for(auto& v:other.vertices)v.position[0]+=2;
        const std::array<resources::Mesh,2> scene{mesh,other};
        auto bounds=render::scene_bounds(scene);
        const auto left=c.project(scene[0],bounds,100,100);
        const auto right=c.project(scene[1],bounds,100,100);
        check(left[1].x==right[0].x&&left[1].y==right[0].y&&left[1].z==right[0].z);
        check(left[0].x<right[1].x);
        reject([&]{c.project(mesh,render::SceneBounds{},100,100);});
        std::cout<<"Orbit camera projection, aspect, zoom and reset passed.\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
