#include "mesh_scene.hpp"
#include <stdexcept>
#include <map>
#include <set>
namespace ep45::client::render {
MeshScene::MeshScene(ID3D11Device* device,const std::vector<resources::Mesh>& meshes,const resources::Texture& texture)
    :MeshScene(device,meshes,std::vector<const resources::Texture*>(meshes.size(),&texture)){}
MeshScene::MeshScene(ID3D11Device* device,const std::vector<resources::Mesh>& meshes,
                    const std::vector<const resources::Texture*>& textures)
    :meshes_(meshes),bounds_(scene_bounds(meshes)){
    if(meshes.size()>32||textures.size()!=meshes.size())
        throw std::invalid_argument("Scene draw count or material mapping invalid");
    std::uint64_t bytes=0;
    std::set<const resources::Texture*> unique;
    for(const auto* t:textures){
        if(!t||!t->width||!t->height||std::uint64_t(t->width)*t->height*4!=t->rgba.size())
            throw std::invalid_argument("Invalid scene texture");
        if(unique.insert(t).second)bytes+=t->rgba.size();
    }
    if(bytes>64ULL*1024*1024)throw std::invalid_argument("Scene texture upload budget exceeded");
    draws_.reserve(meshes.size());
    std::map<const resources::Texture*,Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> uploaded;
    for(std::size_t i=0;i<meshes.size();++i){
        const auto* texture=textures[i];
        auto it=uploaded.find(texture);
        if(it==uploaded.end())it=uploaded.emplace(texture,upload_texture(device,*texture)).first;
        draws_.push_back(std::make_unique<MeshDraw>(device,meshes[i],it->second));
    }
}
void MeshScene::draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* target,ID3D11DepthStencilView* depth,
                     UINT width,UINT height,const OrbitCamera& camera){
    for(std::size_t i=0;i<draws_.size();++i)
        draws_[i]->draw(context,target,depth,width,height,camera.project(meshes_[i],bounds_,width,height),i==0);
}
}
