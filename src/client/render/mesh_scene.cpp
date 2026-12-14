#include "mesh_scene.hpp"
#include <stdexcept>
namespace ep45::client::render {
MeshScene::MeshScene(ID3D11Device* device,const std::vector<resources::Mesh>& meshes,const resources::Texture& texture)
    :meshes_(meshes),bounds_(scene_bounds(meshes)){
    // All patches reference the same immutable GPU texture.
    if(meshes.size()>16||texture.rgba.size()>64ULL*1024*1024)
        throw std::invalid_argument("Multi-patch preview exceeds texture or patch budget");
    draws_.reserve(meshes.size());
    for(const auto& mesh:meshes){
        auto* shared=draws_.empty()?nullptr:draws_.front()->texture_view();
        draws_.push_back(std::make_unique<MeshDraw>(device,mesh,texture,shared));
    }
}
void MeshScene::draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* target,ID3D11DepthStencilView* depth,
                     UINT width,UINT height,const OrbitCamera& camera){
    for(std::size_t i=0;i<draws_.size();++i)
        draws_[i]->draw(context,target,depth,width,height,camera.project(meshes_[i],bounds_,width,height),i==0);
}
}
