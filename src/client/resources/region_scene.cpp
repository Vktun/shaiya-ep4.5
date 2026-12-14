#include "region_scene.hpp"
#include "static_world.hpp"
#include <map>
#include <array>
#include <stdexcept>
#include <utility>
namespace ep45::client::resources {
namespace {
std::string normalized(std::string_view value){
    if(value.empty()||value.size()>1024)throw std::invalid_argument("Invalid resource reference");
    std::string out;
    for(std::size_t begin=0;;){
        const auto end=value.find_first_of("/\\",begin);
        auto part=value.substr(begin,end==std::string_view::npos?end:end-begin);
        if(part.empty()||part=="."||part=="..")throw std::invalid_argument("Unsafe resource reference");
        if(!out.empty())out+='/';
        for(unsigned char c:part){
            if(c<32||c==127||c==':')throw std::invalid_argument("Unsafe resource reference");
            out+=static_cast<char>(c>='A'&&c<='Z'?c+32:c);
        }
        if(end==std::string_view::npos)break;
        begin=end+1;
    }
    return out;
}
std::string resolve(std::string_view root,std::string_view ref,bool texture){
    auto path=normalized(ref);
    if(texture&&path.ends_with(".tga"))path.replace(path.size()-4,4,".dds");
    if(!path.ends_with(texture?".dds":".smod"))throw std::invalid_argument("Unsupported asset suffix");
    return root=="-"?path:normalized(root)+"/"+path;
}
}
TerrainMaterials load_terrain_materials(Archive& archive,const Terrain& terrain,std::string_view texture_root){
    if(texture_root!="-")(void)normalized(texture_root);
    TerrainMaterials out;
    out.layer_texture_ids.resize(terrain.layers().size(),TerrainMaterials::no_texture);
    std::array<bool,256> used{};
    for(std::uint32_t x=0;x<terrain.grid_size();++x)
        for(std::uint32_t z=0;z<terrain.grid_size();++z)
            used[terrain.texture_index(x,z)]=true;
    std::map<std::string,std::size_t> ids;
    std::uint64_t bytes=0;
    for(std::size_t i=0;i<terrain.layers().size()&&i<255;++i){
        if(!used[i])continue;
        auto path=normalized(terrain.layers()[i].texture);
        if(!path.ends_with(".dds")&&!path.ends_with(".tga"))
            throw std::invalid_argument("Unsupported terrain texture suffix");
        if(texture_root!="-")path=normalized(normalized(texture_root)+"/"+path);
        // Prefer the exact referenced file; only absent TGA may resolve to DDS.
        if(!archive.assets().contains(path)&&path.ends_with(".tga"))
            path.replace(path.size()-4,4,".dds");
        const auto key=normalized(archive.find(path).path);
        if(auto found=ids.find(key);found!=ids.end()){
            out.layer_texture_ids[i]=found->second;continue;
        }
        const auto raw=archive.read(key);
        auto t=key.ends_with(".tga")?decode_tga(raw):decode_dds(raw);
        bytes+=t.rgba.size();
        if(bytes>64ULL*1024*1024)throw std::runtime_error("Terrain material texture budget exceeded");
        const auto id=out.textures.size();
        ids.emplace(key,id);out.layer_texture_ids[i]=id;
        out.paths.push_back(key);out.textures.push_back(std::move(t));
    }
    return out;
}
RegionScene load_building_region(Archive& archive,std::string_view wld,std::string_view ground,
                                 TerrainPatch region,std::string_view model_root,std::string_view texture_root){
    if(model_root!="-")(void)normalized(model_root);
    if(texture_root!="-")(void)normalized(texture_root);
    RegionScene out;
    const auto data=archive.read(wld);
    const auto terrain=Terrain::decode(data);
    const auto objects=decode_field_objects(data,terrain);
    out.meshes=make_terrain_region(terrain,region);
    out.terrain_patches=out.meshes.size();
    std::map<std::string,std::size_t> texture_ids;
    std::map<std::string,StaticModel> models;
    std::uint64_t texture_bytes=0,model_bytes=0,vertices=0,indices=0;
    for(const auto& m:out.meshes){vertices+=m.vertices.size();indices+=m.indices.size();}
    auto texture=[&](std::string_view path){
        const auto key=normalized(archive.find(path).path);
        if(auto i=texture_ids.find(key);i!=texture_ids.end())return i->second;
        auto t=decode_dds(archive.read(key));
        texture_bytes+=t.rgba.size();
        if(texture_bytes>64ULL*1024*1024)throw std::runtime_error("Unique texture budget exceeded");
        const auto id=out.textures.size();
        out.textures.push_back(std::move(t));texture_ids.emplace(key,id);return id;
    };
    out.material_ids.resize(out.meshes.size(),texture(ground));
    const auto& group=objects.groups[0];
    for(const auto& p:group.instances){
        if(p.position[0]<2.0*region.x||p.position[0]>2.0*(region.x+region.cells_x)||
           p.position[2]<2.0*region.z||p.position[2]>2.0*(region.z+region.cells_z))continue;
        if(++out.buildings>32)throw std::runtime_error("Building instance budget exceeded; select a smaller region");
        const auto key=normalized(archive.find(resolve(model_root,group.assets.at(p.asset),false)).path);
        auto it=models.find(key);
        if(it==models.end()){
            const auto size=archive.find(key).size;
            model_bytes+=size;
            if(model_bytes>64ULL*1024*1024)throw std::runtime_error("Model cache budget exceeded");
            auto model=decode_smod(archive.read(key));
            it=models.emplace(key,std::move(model)).first;
        }
        const auto& model=it->second;
        if(model.surfaces.empty())throw std::runtime_error("Building has no renderable surfaces");
        for(const auto& m:model.surfaces){
            vertices+=m.vertices.size();indices+=m.indices.size();
            if(out.meshes.size()>=32||vertices>500000||indices>3000000)
                throw std::runtime_error("Scene geometry budget exceeded; select a smaller region");
            if(m.vertices.empty()||m.indices.empty())throw std::runtime_error("Empty building surface");
            const auto id=texture(resolve(texture_root,m.texture_name,true));
            out.meshes.push_back(place_preview(m,p));out.material_ids.push_back(id);
        }
    }
    out.models=models.size();return out;
}
}
