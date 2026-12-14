#define NOMINMAX
#include "mesh_scene.hpp"
#include "terrain_mesh.hpp"
#include "static_world.hpp"
#include "region_scene.hpp"
#include "environment.hpp"
#include "archive.hpp"
#include <windowsx.h>
#include <dxgi.h>
#include <charconv>
#include <iostream>
#include <memory>
#include <stdexcept>
using Microsoft::WRL::ComPtr;
using namespace ep45::client;
namespace {
struct Viewer {
    const std::vector<resources::Mesh>& meshes;
    bool terrain=false;
    render::OrbitCamera camera;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    std::unique_ptr<render::MeshScene> pipeline;
    UINT width=0,height=0,frames=0;
    bool dirty=true,dragging=false;
    POINT last{};
    void start(HWND window,const std::vector<const resources::Texture*>& textures){
        DXGI_SWAP_CHAIN_DESC sd{};sd.BufferDesc.Width=640;sd.BufferDesc.Height=480;
        sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;sd.SampleDesc.Count=1;
        sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=1;
        sd.OutputWindow=window;sd.Windowed=TRUE;sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0,actual{};
        render::check(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,
            D3D11_SDK_VERSION,&sd,&swap,&device,&actual,&context),"Create viewer swap chain");
        pipeline=std::make_unique<render::MeshScene>(device.Get(),meshes,textures);
        reset_camera();
        RECT r{};GetClientRect(window,&r);resize(static_cast<UINT>(r.right),static_cast<UINT>(r.bottom));
    }
    void resize(UINT w,UINT h){
        width=w;height=h;dirty=true;if(!swap||!w||!h)return;
        context->OMSetRenderTargets(0,nullptr,nullptr);
        target.Reset();depth.Reset();
        render::check(swap->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0),"Resize viewer buffers");
        ComPtr<ID3D11Texture2D> back;
        render::check(swap->GetBuffer(0,IID_PPV_ARGS(&back)),"Get viewer back buffer");
        render::check(device->CreateRenderTargetView(back.Get(),nullptr,&target),"Create viewer target");
        D3D11_TEXTURE2D_DESC dd{};dd.Width=w;dd.Height=h;dd.MipLevels=1;dd.ArraySize=1;
        dd.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;dd.SampleDesc.Count=1;dd.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> tex;render::check(device->CreateTexture2D(&dd,nullptr,&tex),"Create viewer depth");
        render::check(device->CreateDepthStencilView(tex.Get(),nullptr,&depth),"Create viewer depth view");
    }
    void reset_camera(){camera.reset();if(terrain)camera.rotate(0,-1.2);}
    void draw(){
        if(!width||!height||!target)return;
        pipeline->draw(context.Get(),target.Get(),depth.Get(),width,height,camera);
        render::check(swap->Present(1,0),"Present viewer");++frames;dirty=false;
    }
};
LRESULT CALLBACK window_proc(HWND window,UINT msg,WPARAM wp,LPARAM lp){
    auto* v=reinterpret_cast<Viewer*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        v=static_cast<Viewer*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(v));
    }
    // Never allow C++ exceptions across the Win32 callback.
    try{
        switch(msg){
        case WM_SIZE:if(v)v->resize(LOWORD(lp),HIWORD(lp));return 0;
        case WM_LBUTTONDOWN:if(v){v->dragging=true;v->last={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};SetCapture(window);}return 0;
        case WM_LBUTTONUP:if(v){v->dragging=false;ReleaseCapture();}return 0;
        case WM_CAPTURECHANGED:if(v)v->dragging=false;return 0;
        case WM_MOUSEMOVE:if(v&&v->dragging){POINT now{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};v->camera.rotate((now.x-v->last.x)*0.01,(now.y-v->last.y)*0.01);v->last=now;v->dirty=true;}return 0;
        case WM_MOUSEWHEEL:if(v){v->camera.zoom(GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);v->dirty=true;}return 0;
        case WM_KEYDOWN:
            if(wp==VK_ESCAPE){DestroyWindow(window);return 0;}
            if(v&&wp=='R'){v->reset_camera();v->dirty=true;}return 0;
        case WM_PAINT:{PAINTSTRUCT ps{};BeginPaint(window,&ps);EndPaint(window,&ps);if(v)v->dirty=true;return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_DESTROY:PostQuitMessage(0);return 0;
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';PostQuitMessage(1);return 0;}
    return DefWindowProcW(window,msg,wp,lp);
}
}
int main(int argc,char** argv){
    if(argc<6){std::cerr<<"Usage: ep45-client-viewer SAH SAF 3do|3dc|cape MESH DDS [--smoke] | wld WLD DDS X Z NX NZ [--smoke] | wld-building WLD TERRAIN_DDS X Z NX NZ INSTANCE SMOD DDS_PER_SURFACE... [--smoke] | wld-scene WLD GROUND X Z NX NZ MODEL_ROOT TEXTURE_ROOT [--smoke] | wld-layered WLD FALLBACK X Z NX NZ MODEL_ROOT TEXTURE_ROOT TERRAIN_ROOT [--smoke] | wld-vani WLD GROUND X Z NX NZ GROUP INSTANCE VANI FRAME DDS_PER_SURFACE... [--smoke]\n";return 2;}
    try{
        const std::string_view type=argv[3];const bool animated=type=="wld-vani";
        const bool building=type=="wld-building"||animated;
        const bool layered=type=="wld-layered";
        const bool automatic=type=="wld-scene"||layered;
        const bool terrain=type=="wld"||building||automatic;
        const bool smoke=std::string_view(argv[argc-1])=="--smoke";
        const int args=argc-(smoke?1:0);
        if((building&&args<(animated?15:13))||(!building&&args!=(layered?13:automatic?12:terrain?10:6)))throw std::invalid_argument("Invalid viewer arguments");
        if(!terrain&&type!="3do"&&type!="3dc"&&type!="cape")throw std::invalid_argument("Unknown mesh layout");
        resources::Archive archive(argv[1],argv[2]);
        std::vector<resources::Mesh> meshes;
        std::vector<resources::Texture> textures;
        std::vector<std::size_t> material_ids;
        if(!automatic)textures.push_back(resources::decode_dds(archive.read(argv[5])));
        if(terrain){
            auto number=[](std::string_view text){
                std::uint32_t n=0;auto result=std::from_chars(text.data(),text.data()+text.size(),n);
                if(result.ec!=std::errc{}||result.ptr!=text.data()+text.size())throw std::invalid_argument("Invalid terrain region option");
                return n;
            };
            if(automatic){
                auto scene=resources::load_building_region(archive,argv[4],argv[5],
                    {number(argv[6]),number(argv[7]),number(argv[8]),number(argv[9])},argv[10],argv[11],layered?argv[12]:"");
                std::cout<<"Region buildings="<<scene.buildings<<" models="<<scene.models<<" textures="<<scene.textures.size()<<" draws="<<scene.meshes.size()<<'\n';
                meshes=std::move(scene.meshes);textures=std::move(scene.textures);material_ids=std::move(scene.material_ids);
            }else{
            auto bytes=archive.read(argv[4]);
            const auto field=resources::Terrain::decode(bytes);
            const resources::TerrainPatch region{number(argv[6]),number(argv[7]),number(argv[8]),number(argv[9])};
            meshes=resources::make_terrain_region(field,region);material_ids.resize(meshes.size(),0);
            if(building){
                const auto objects=resources::decode_field_objects(bytes,field);
                const auto group_index=animated?number(argv[10]):0;
                if(animated&&group_index!=4&&group_index!=5)throw std::invalid_argument("VAni group must be 4 or 5");
                const auto& group=objects.groups[group_index];
                const auto index=number(argv[animated?11:10]);
                const auto model_path=argv[animated?12:11];
                const int first_texture=animated?14:12;
                if(index>=group.instances.size())throw std::invalid_argument("Building instance out of range");
                const auto& placement=group.instances[index];
                auto basename=[](std::string_view name){
                    auto last=name.find_last_of("/\\");if(last!=std::string_view::npos)name.remove_prefix(last+1);
                    std::string result(name);for(auto& c:result)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);
                    return result;
                };
                if(basename(group.assets[placement.asset])!=basename(model_path))
                    throw std::invalid_argument("Model name differs from WLD asset");
                if(placement.position[0]<2.0*region.x||placement.position[0]>2.0*(region.x+region.cells_x)||
                   placement.position[2]<2.0*region.z||placement.position[2]>2.0*(region.z+region.cells_z))
                    throw std::invalid_argument("Building origin outside selected preview region");
                auto surfaces=animated?resources::decode_vani_frame(archive.read(model_path),number(argv[13])).surfaces:
                    resources::decode_smod(archive.read(model_path)).surfaces;
                if(surfaces.empty()||surfaces.size()>16||args!=first_texture+static_cast<int>(surfaces.size()))
                    throw std::invalid_argument("Provide exactly one DDS path per model surface (1..16)");
                std::uint64_t budget=std::uint64_t(meshes.size())*textures.front().rgba.size();
                if(budget>64ULL*1024*1024)throw std::invalid_argument("Terrain texture budget exceeded");
                for(std::size_t i=0;i<surfaces.size();++i){
                    // Explicit material paths; no guessed TGA/DDS or archive folder conversion.
                    auto texture=resources::decode_dds(archive.read(argv[first_texture+i]));
                    budget+=texture.rgba.size();
                    if(budget>64ULL*1024*1024)throw std::invalid_argument("Scene texture budget exceeded");
                    meshes.push_back(resources::place_preview(surfaces[i],placement));
                    material_ids.push_back(textures.size());textures.push_back(std::move(texture));
                }
            }
            }
        }else{
            const auto layout=type=="3do"?resources::MeshLayout::object_3do:type=="3dc"?resources::MeshLayout::skeletal_3dc:resources::MeshLayout::cape_3dc;
            meshes.push_back(resources::decode_mesh(archive.read(argv[4]),layout));material_ids.push_back(0);
        }
        std::vector<const resources::Texture*> materials;
        for(auto index:material_ids)materials.push_back(&textures.at(index));
        Viewer viewer{meshes,terrain};
        const auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};wc.lpfnWndProc=window_proc;wc.hInstance=instance;wc.lpszClassName=L"Ep45MeshViewer";
        wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        if(!RegisterClassW(&wc))throw std::runtime_error("Register viewer window failed");
        HWND window=CreateWindowExW(0,wc.lpszClassName,terrain?L"EP4.5 terrain diagnostic - drag / wheel / R / Esc":L"EP4.5 model diagnostic - drag / wheel / R / Esc",
            WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,800,600,nullptr,nullptr,instance,&viewer);
        if(!window)throw std::runtime_error("Create viewer window failed");
        struct WindowOwner{HWND h;~WindowOwner(){if(IsWindow(h))DestroyWindow(h);}} owner{window};
        viewer.start(window,materials);ShowWindow(window,smoke?SW_SHOWNOACTIVATE:SW_SHOW);
        if(smoke){
            viewer.draw();
            viewer.camera.rotate(0.4,0.2);viewer.camera.zoom(1);
            const auto old_width=viewer.width,old_height=viewer.height;
            // Exercise actual WM_SIZE/ResizeBuffers via window resize.
            if(!SetWindowPos(window,nullptr,0,0,640,480,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))
                throw std::runtime_error("Smoke resize failed");
            if(!viewer.width||!viewer.height||(viewer.width==old_width&&viewer.height==old_height))
                throw std::runtime_error("Smoke resize did not change client size");
            viewer.draw();
            if(viewer.frames!=2)throw std::runtime_error("Viewer did not present two frames");
            MSG pending{};
            while(PeekMessageW(&pending,nullptr,0,0,PM_REMOVE)){
                if(pending.message==WM_QUIT&&pending.wParam!=0)throw std::runtime_error("Viewer callback failed");
                if(pending.message!=WM_QUIT){TranslateMessage(&pending);DispatchMessageW(&pending);}
            }
            std::cout<<"Viewer presented 2 frames with camera and resize. patches="<<meshes.size()<<'\n';return 0;
        }
        MSG msg{};
        for(;;){
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                if(msg.message==WM_QUIT)return static_cast<int>(msg.wParam);
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            if(viewer.dirty&&viewer.width&&viewer.height)viewer.draw();
            else WaitMessage();
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
