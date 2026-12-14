#define NOMINMAX
#include "mesh_draw.hpp"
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
    const resources::Mesh& mesh;
    render::OrbitCamera camera;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    std::unique_ptr<render::MeshDraw> pipeline;
    UINT width=0,height=0,frames=0;
    bool dirty=true,dragging=false;
    POINT last{};
    void start(HWND window,const resources::Texture& texture){
        DXGI_SWAP_CHAIN_DESC sd{};sd.BufferDesc.Width=640;sd.BufferDesc.Height=480;
        sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;sd.SampleDesc.Count=1;
        sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=1;
        sd.OutputWindow=window;sd.Windowed=TRUE;sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0,actual{};
        render::check(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,
            D3D11_SDK_VERSION,&sd,&swap,&device,&actual,&context),"Create viewer swap chain");
        pipeline=std::make_unique<render::MeshDraw>(device.Get(),mesh,texture);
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
    void draw(){
        if(!width||!height||!target)return;
        const auto projected=camera.project(mesh,width,height);
        pipeline->draw(context.Get(),target.Get(),depth.Get(),width,height,projected);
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
            if(v&&wp=='R'){v->camera.reset();v->dirty=true;}return 0;
        case WM_PAINT:{PAINTSTRUCT ps{};BeginPaint(window,&ps);EndPaint(window,&ps);if(v)v->dirty=true;return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_DESTROY:PostQuitMessage(0);return 0;
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';PostQuitMessage(1);return 0;}
    return DefWindowProcW(window,msg,wp,lp);
}
}
int main(int argc,char** argv){
    if(argc!=6&&argc!=7){std::cerr<<"Usage: ep45-client-viewer SAH SAF 3do|3dc|cape MESH DDS [--smoke]\n";return 2;}
    try{
        const bool smoke=argc==7&&std::string_view(argv[6])=="--smoke";
        if(argc==7&&!smoke)throw std::invalid_argument("Unknown viewer option");
        std::string_view type=argv[3];if(type!="3do"&&type!="3dc"&&type!="cape")throw std::invalid_argument("Unknown mesh layout");
        const auto layout=type=="3do"?resources::MeshLayout::object_3do:type=="3dc"?resources::MeshLayout::skeletal_3dc:resources::MeshLayout::cape_3dc;
        resources::Archive archive(argv[1],argv[2]);const auto mesh=resources::decode_mesh(archive.read(argv[4]),layout);
        const auto tex=resources::decode_dds(archive.read(argv[5]));
        Viewer viewer{mesh};
        const auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};wc.lpfnWndProc=window_proc;wc.hInstance=instance;wc.lpszClassName=L"Ep45MeshViewer";
        wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        if(!RegisterClassW(&wc))throw std::runtime_error("Register viewer window failed");
        HWND window=CreateWindowExW(0,wc.lpszClassName,L"EP4.5 model diagnostic - drag / wheel / R / Esc",
            WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,800,600,nullptr,nullptr,instance,&viewer);
        if(!window)throw std::runtime_error("Create viewer window failed");
        struct WindowOwner{HWND h;~WindowOwner(){if(IsWindow(h))DestroyWindow(h);}} owner{window};
        viewer.start(window,tex);ShowWindow(window,smoke?SW_SHOWNOACTIVATE:SW_SHOW);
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
            std::cout<<"Viewer presented 2 frames with camera and resize.\n";return 0;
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
