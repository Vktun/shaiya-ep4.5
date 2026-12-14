// Windows-only offline mesh/texture diagnostic, not a game window or skinning engine.
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <fcntl.h>
#include <io.h>
#include "archive.hpp"
#include "mesh.hpp"
#include "texture.hpp"
#include "mesh_scene.hpp"
#include "terrain_mesh.hpp"
#include "terrain_material.hpp"
#include "region_scene.hpp"
#include <charconv>
#include <algorithm>
#include <array>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace ep45::client::resources;
namespace {
constexpr UINT width=128,height=128;
using ep45::client::render::check;
using Vertex=ep45::client::render::ProjectedVertex;
std::vector<Vertex> fit(const Mesh& mesh,bool terrain){
    if(mesh.vertices.empty()||mesh.indices.empty())throw std::runtime_error("Empty mesh");
    std::array<double,3> lo{},hi{};
    for(unsigned j=0;j<3;++j)lo[j]=hi[j]=mesh.vertices.front().position[j];
    for(const auto& v:mesh.vertices)for(unsigned j=0;j<3;++j){
        lo[j]=std::min(lo[j],double(v.position[j]));hi[j]=std::max(hi[j],double(v.position[j]));
    }
    const unsigned vertical=terrain?2:1,depth=terrain?1:2;
    const double extent=std::max(hi[0]-lo[0],hi[vertical]-lo[vertical]);
    if(extent<=0)throw std::runtime_error("Mesh has no diagnostic projection");
    std::vector<Vertex> result;result.reserve(mesh.vertices.size());
    for(const auto& v:mesh.vertices){
        // Fit an orthographic XY mesh or XZ terrain diagnostic view, no source vertex mutation.
        const auto x=(v.position[0]-(lo[0]+hi[0])/2)*1.6/extent;
        const auto y=(v.position[vertical]-(lo[vertical]+hi[vertical])/2)*1.6/extent;
        const auto z=hi[depth]>lo[depth]?0.1+0.8*(v.position[depth]-lo[depth])/(hi[depth]-lo[depth]):0.5;
        result.push_back({float(x),float(y),float(z),v.uv[0],v.uv[1]});
    }
    return result;
}
std::vector<unsigned char> render(const std::vector<Mesh>& meshes,const Texture& texture,bool terrain,bool region){
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0,actual{};
    // WARP is deterministic software Direct3D; no physical GPU or display needed.
    check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,D3D11_SDK_VERSION,&device,&actual,&context),"Create WARP device");
    D3D11_TEXTURE2D_DESC td{};
    td.Width=width;td.Height=height;td.MipLevels=1;td.ArraySize=1;td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count=1;td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target;check(device->CreateTexture2D(&td,nullptr,&target),"Create render target");
    ComPtr<ID3D11RenderTargetView> rtv;check(device->CreateRenderTargetView(target.Get(),nullptr,&rtv),"Create target view");
    auto depth_desc=td;depth_desc.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;depth_desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;check(device->CreateTexture2D(&depth_desc,nullptr,&depth),"Create depth texture");
    ComPtr<ID3D11DepthStencilView> dsv;check(device->CreateDepthStencilView(depth.Get(),nullptr,&dsv),"Create depth view");
    if(region){
        ep45::client::render::MeshScene scene(device.Get(),meshes,texture);
        ep45::client::render::OrbitCamera camera;camera.rotate(0,-1.5);
        scene.draw(context.Get(),rtv.Get(),dsv.Get(),width,height,camera);
    }else{
        ep45::client::render::MeshDraw pipeline(device.Get(),meshes.front(),texture);
        pipeline.draw(context.Get(),rtv.Get(),dsv.Get(),width,height,fit(meshes.front(),terrain));
    }
    auto staging_desc=td;staging_desc.Usage=D3D11_USAGE_STAGING;staging_desc.BindFlags=0;staging_desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;check(device->CreateTexture2D(&staging_desc,nullptr,&staging),"Create readback texture");
    context->CopyResource(staging.Get(),target.Get());
    std::vector<unsigned char> rgb(width*height*3);
    D3D11_MAPPED_SUBRESOURCE mapped{};check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped),"Read back rendered pixels");
    for(UINT y=0;y<height;++y){
        const auto* row=static_cast<const unsigned char*>(mapped.pData)+std::size_t(y)*mapped.RowPitch;
        for(UINT x=0;x<width;++x)std::copy_n(row+x*4,3,rgb.begin()+(std::size_t(y)*width+x)*3);
    }
    context->Unmap(staging.Get(),0);return rgb;
}
}
int main(int argc,char** argv){
    if(argc!=6&&argc!=10&&argc!=11){std::cerr<<"Usage: ep45-client-preview SAH SAF 3do|3dc|cape MESH_PATH DDS_PATH | wld|wld-region WLD DDS GRID_X GRID_Z CELLS_X CELLS_Z | wld-layered WLD FALLBACK X Z NX NZ TERRAIN_ROOT (PPM to stdout)\n";return 2;}
    try{
        const std::string_view type=argv[3];
        const bool layered=type=="wld-layered";
        const bool region=type=="wld-region"||layered;
        const bool terrain=type=="wld"||region;
        if((terrain&&argc!=(layered?11:10))||(!terrain&&(argc!=6||(type!="3do"&&type!="3dc"&&type!="cape"))))throw std::runtime_error("Invalid preview layout or arguments");
        const auto layout=type=="3do"?MeshLayout::object_3do:type=="3dc"?MeshLayout::skeletal_3dc:MeshLayout::cape_3dc;
        Archive archive(argv[1],argv[2]);
        std::vector<Mesh> meshes;
        Texture texture;
        if(terrain){
            auto number=[](std::string_view s){
                std::uint32_t n=0;const auto r=std::from_chars(s.data(),s.data()+s.size(),n);
                if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size())throw std::invalid_argument("Invalid terrain patch option");
                return n;
            };
            const TerrainPatch patch{number(argv[6]),number(argv[7]),number(argv[8]),number(argv[9])};
            const auto field=Terrain::decode(archive.read(argv[4]));
            if(region)meshes=make_terrain_region(field,patch);
            else meshes.push_back(make_terrain_mesh(field,patch));
            if(layered){texture=load_layered_ground(archive,field,patch,argv[5],argv[10]).image;for(auto& m:meshes)set_region_uv(m,patch);}
        }else meshes.push_back(decode_mesh(archive.read(argv[4]),layout));
        if(!layered)texture=decode_dds(archive.read(argv[5]));
        const auto image=render(meshes,texture,terrain,region);
        if(_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("Cannot configure binary output");
        std::cout<<"P6\n"<<width<<' '<<height<<"\n255\n";
        std::cout.write(reinterpret_cast<const char*>(image.data()),static_cast<std::streamsize>(image.size()));
        if(!std::cout)throw std::runtime_error("Preview output failed");return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
