#include "archive.hpp"
#include "texture.hpp"
#include "sdata.hpp"
#include "mesh.hpp"
#include "terrain.hpp"
#include "static_world.hpp"
#include "region_scene.hpp"
#include "environment.hpp"
#include <charconv>
#include <algorithm>
#include <array>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace ep45::client::resources;
int main(int argc,char** argv){
    const bool layered=argc==13&&std::string_view(argv[3])=="region-layered-info";
    const bool bake=argc==11&&std::string_view(argv[3])=="layer-rgba";
    const bool region=(argc==12&&std::string_view(argv[3])=="region-info")||layered;
    const bool vani=argc==6&&(std::string_view(argv[3])=="vani-info"||std::string_view(argv[3])=="vani-obj");
    const bool materials=argc==6&&std::string_view(argv[3])=="terrain-textures";
    if(argc!=5&&!region&&!bake&&!materials&&!vani){std::cerr<<"Usage: ep45-client-decode SAH SAF dds-info|dds-rgba|tga-info|tga-rgba|monster-info|3do-info|3dc-info|cape-info|3do-obj|3dc-obj|cape-obj|wld-info|wld-materials|wld-objects|smod-info|wtr-info PATH | vani-info|vani-obj PATH FRAME | terrain-textures WLD TEXTURE_ROOT | region-info WLD GROUND X Z NX NZ MODEL_ROOT TEXTURE_ROOT | region-layered-info ... TERRAIN_ROOT | layer-rgba WLD FALLBACK X Z NX NZ TERRAIN_ROOT\n";return 2;}
    try{
        Archive a(argv[1],argv[2]);
        if(vani){
            std::string_view text=argv[5];std::uint32_t frame=0;
            auto parsed=std::from_chars(text.data(),text.data()+text.size(),frame);
            if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size())throw std::invalid_argument("Invalid VAni frame option");
            const auto model=decode_vani_frame(a.read(argv[4]),frame);
            if(std::string_view(argv[3])=="vani-obj"){
                if(model.surfaces.size()!=1)throw std::invalid_argument("OBJ export requires one VAni surface");
                write_obj(std::cout,model.surfaces.front());
            }else{
                std::cout<<"VAni frames="<<model.frames<<" selected="<<model.selected_frame<<" surfaces="<<model.surfaces.size()<<'\n';
                for(std::size_t i=0;i<model.surfaces.size();++i)std::cout<<"surface="<<i<<" vertices="<<model.surfaces[i].vertices.size()<<" triangles="<<model.surfaces[i].indices.size()/3<<'\n';
            }
            return std::cout?0:1;
        }
        if(materials){
            const auto terrain=Terrain::decode(a.read(argv[4]));
            const auto loaded=load_terrain_materials(a,terrain,argv[5]);
            std::cout<<"Terrain textures="<<loaded.textures.size()<<'\n';
            for(std::size_t i=0;i<loaded.layer_texture_ids.size();++i){
                const auto id=loaded.layer_texture_ids[i];
                if(id==TerrainMaterials::no_texture)continue;
                const auto& t=loaded.textures.at(id);
                std::cout<<"layer="<<i<<" texture="<<id<<" width="<<t.width<<" height="<<t.height<<'\n';
            }
            return std::cout?0:1;
        }
        if(region||bake){
            auto number=[](std::string_view text){
                std::uint32_t n=0;auto result=std::from_chars(text.data(),text.data()+text.size(),n);
                if(result.ec!=std::errc{}||result.ptr!=text.data()+text.size())throw std::invalid_argument("Invalid region option");
                return n;
            };
            const TerrainPatch patch{number(argv[6]),number(argv[7]),number(argv[8]),number(argv[9])};
            if(bake){
                const auto terrain=Terrain::decode(a.read(argv[4]));
                const auto image=load_layered_ground(a,terrain,patch,argv[5],argv[10]);
#ifdef _WIN32
                if(_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("Cannot configure binary output");
#endif
                std::cout.write(reinterpret_cast<const char*>(image.image.rgba.data()),static_cast<std::streamsize>(image.image.rgba.size()));
                return std::cout?0:1;
            }
            const auto scene=load_building_region(a,argv[4],argv[5],patch,argv[10],argv[11],layered?argv[12]:"");
            std::cout<<"Region buildings="<<scene.buildings<<" models="<<scene.models
                <<" textures="<<scene.textures.size()<<" draws="<<scene.meshes.size()<<'\n';
            return std::cout?0:1;
        }
        auto data=a.read(argv[4]);std::string_view command=argv[3];
        if(command=="wtr-info"){
            const auto water=decode_wtr(data);
            std::cout<<"WTR textures="<<water.textures.size()<<" unknown1="<<water.unknown1<<" unknown2="<<water.unknown2<<" unknown3="<<water.unknown3<<'\n';
            for(std::size_t i=0;i<water.textures.size();++i){
                std::cout<<"texture="<<i<<" name_hex=";
                constexpr char hex[]="0123456789abcdef";
                for(unsigned char c:water.textures[i])std::cout<<hex[c>>4]<<hex[c&15];
                std::cout<<'\n';
            }
        }else if(command=="wld-info"){
            const auto terrain=Terrain::decode(data);
            float low=terrain.height(0,0),high=low;
            for(std::uint32_t x=0;x<terrain.grid_size();++x)for(std::uint32_t z=0;z<terrain.grid_size();++z){
                const auto h=terrain.height(x,z);low=std::min(low,h);high=std::max(high,h);
            }
            std::cout<<"FLD map_size="<<terrain.map_size()<<" grid="<<terrain.grid_size()
                     <<" layers="<<terrain.layers().size()<<" preview_height_min="<<low<<" preview_height_max="<<high
                     <<" terrain_bytes="<<terrain.consumed_bytes()<<" unparsed_bytes="<<data.size()-terrain.consumed_bytes()<<'\n';
        }else if(command=="wld-materials"){
            const auto terrain=Terrain::decode(data);
            std::array<std::uint64_t,256> counts{};
            for(std::uint32_t x=0;x<terrain.grid_size();++x)
                for(std::uint32_t z=0;z<terrain.grid_size();++z)
                    ++counts[terrain.texture_index(x,z)];
            std::cout<<"FLD materials="<<terrain.layers().size()<<" unassigned="<<counts[255]<<'\n';
            // Names are raw fixed-field bytes; hex avoids locale and terminal escapes.
            const auto hex=[](const std::string& name){
                constexpr char digits[]="0123456789abcdef";
                std::string result;
                for(unsigned char ch:name){result+=digits[ch>>4];result+=digits[ch&15];}
                return result;
            };
            for(std::size_t i=0;i<terrain.layers().size();++i){
                const auto& layer=terrain.layers()[i];
                std::cout<<"layer="<<i<<" samples="<<(i==255?0:counts[i])
                         <<" tile_size="<<layer.tile_size<<" texture_hex="<<hex(layer.texture)
                         <<" walk_sound_hex="<<hex(layer.walk_sound)<<'\n';
            }
        }else if(command=="smod-info"){
            const auto model=decode_smod(data);
            std::cout<<"SMOD surfaces="<<model.surfaces.size()<<" collision="<<model.collision.size()<<'\n';
            for(std::size_t i=0;i<model.surfaces.size();++i)
                std::cout<<"surface="<<i<<" vertices="<<model.surfaces[i].vertices.size()<<" triangles="<<model.surfaces[i].indices.size()/3<<'\n';
        }else if(command=="wld-objects"){
            const auto terrain=Terrain::decode(data);
            const auto objects=decode_field_objects(data,terrain);
            for(std::size_t i=0;i<objects.groups.size();++i)
                std::cout<<"group="<<i<<" assets="<<objects.groups[i].assets.size()<<" instances="<<objects.groups[i].instances.size()<<'\n';
            const auto& buildings=objects.groups[0];
            for(std::size_t i=0;i<buildings.instances.size();++i){
                const auto& p=buildings.instances[i];
                std::cout<<"building="<<i<<" asset="<<p.asset<<" position="<<p.position[0]<<','<<p.position[1]<<','<<p.position[2]<<'\n';
            }
            std::cout<<"remaining="<<data.size()-objects.consumed<<'\n';
        }else if(command=="monster-info"){
            const auto monsters=read_plain_monsters(data);
            std::cout<<"Monster records="<<monsters.size()<<'\n';
            for(std::size_t i=0;i<monsters.size();++i){
                const auto& m=monsters[i];std::cout<<"row="<<i<<" model="<<m.model<<" level="<<m.level<<" hp="<<m.hp
                    <<" ai="<<unsigned(m.ai)<<" size="<<unsigned(m.size)<<" element="<<unsigned(m.element)<<'\n';
            }
        }else if(command=="3do-info"||command=="3dc-info"||command=="cape-info"||
                 command=="3do-obj"||command=="3dc-obj"||command=="cape-obj"){
            const auto layout=command.starts_with("3do")?MeshLayout::object_3do:
                command.starts_with("3dc")?MeshLayout::skeletal_3dc:MeshLayout::cape_3dc;
            const auto mesh=decode_mesh(data,layout);
            if(command.ends_with("-obj"))write_obj(std::cout,mesh);
            else std::cout<<"Mesh vertices="<<mesh.vertices.size()<<" triangles="<<mesh.indices.size()/3
                <<" bones="<<mesh.bones.size()<<" texture_name_bytes="<<mesh.texture_name.size()<<'\n';
        }else if(command=="dds-info"||command=="dds-rgba"||command=="tga-info"||command=="tga-rgba"){
            const bool tga=command.starts_with("tga-");
            const auto t=tga?decode_tga(data):decode_dds(data);
            if(command.ends_with("-info"))std::cout<<(tga?"TGA ":"DDS ")<<format_name(t.format)<<" width="<<t.width<<" height="<<t.height<<" mips="<<t.mips<<'\n';
            else{
#ifdef _WIN32
                if(_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("Cannot configure binary output");
#endif
                std::cout.write(reinterpret_cast<const char*>(t.rgba.data()),static_cast<std::streamsize>(t.rgba.size()));
            }
        }else throw std::runtime_error("Unknown decode command");
        if(!std::cout)throw std::runtime_error("Output failed");return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
