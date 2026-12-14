#pragma once
#include "mesh.hpp"
#include <array>
#include <cstdint>
#include <vector>
#include <span>
namespace ep45::client::render {
struct ProjectedVertex {float x,y,z,u,v;};
struct SceneBounds {std::array<double,3> center{};double radius=0;};
SceneBounds scene_bounds(std::span<const resources::Mesh>);
class OrbitCamera {
public:
    void rotate(double yaw_delta,double pitch_delta);
    void zoom(int steps);
    void reset() noexcept;
    std::vector<ProjectedVertex> project(const resources::Mesh&,std::uint32_t width,std::uint32_t height) const;
    std::vector<ProjectedVertex> project(const resources::Mesh&,const SceneBounds&,std::uint32_t width,std::uint32_t height) const;
private:
    double yaw_=0,pitch_=0,scale_=1;
};
}
