#pragma once
#include "mesh.hpp"
#include <array>
#include <cstdint>
#include <vector>
namespace ep45::client::render {
struct ProjectedVertex {float x,y,z,u,v;};
class OrbitCamera {
public:
    void rotate(double yaw_delta,double pitch_delta);
    void zoom(int steps);
    void reset() noexcept;
    std::vector<ProjectedVertex> project(const resources::Mesh&,std::uint32_t width,std::uint32_t height) const;
private:
    double yaw_=0,pitch_=0,scale_=1;
};
}
