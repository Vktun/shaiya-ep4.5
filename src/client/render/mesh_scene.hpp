#pragma once
#include "mesh_draw.hpp"
#include <memory>
namespace ep45::client::render {
// Retains no copy of caller meshes. The mesh vector must outlive this owner.
class MeshScene {
public:
    MeshScene(ID3D11Device*,const std::vector<resources::Mesh>&,const resources::Texture&);
    MeshScene(ID3D11Device*,const std::vector<resources::Mesh>&,const std::vector<const resources::Texture*>&);
    void draw(ID3D11DeviceContext*,ID3D11RenderTargetView*,ID3D11DepthStencilView*,
              UINT width,UINT height,const OrbitCamera&);
private:
    const std::vector<resources::Mesh>& meshes_;
    SceneBounds bounds_;
    std::vector<std::unique_ptr<MeshDraw>> draws_;
};
}
