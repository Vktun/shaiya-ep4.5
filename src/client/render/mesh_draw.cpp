#include "mesh_draw.hpp"
#include <d3dcompiler.h>
#include <iostream>
#include <stdexcept>
#include <utility>
using Microsoft::WRL::ComPtr;
namespace ep45::client::render {
void check(HRESULT hr,const char* operation){
    if(FAILED(hr))throw std::runtime_error(std::string(operation)+" HRESULT="+std::to_string(static_cast<unsigned long>(hr)));
}
namespace {
constexpr char shader[]=R"(
struct VertexInput { float3 position : POSITION; float2 uv : TEXCOORD0; };
struct PixelInput { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
PixelInput vs_main(VertexInput v) {
    PixelInput p; p.position = float4(v.position,1); p.uv=v.uv; return p;
}
Texture2D diffuse : register(t0);
SamplerState texture_sampler : register(s0);
float4 ps_main(PixelInput p) : SV_TARGET { return diffuse.Sample(texture_sampler,p.uv); }
)";
ComPtr<ID3DBlob> compile(const char* entry,const char* profile){
    ComPtr<ID3DBlob> code,errors;
    const auto hr=D3DCompile(shader,sizeof(shader)-1,"ep45-preview",nullptr,nullptr,entry,profile,
        D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&errors);
    if(FAILED(hr)&&errors)std::cerr.write(static_cast<const char*>(errors->GetBufferPointer()),static_cast<std::streamsize>(errors->GetBufferSize()));
    check(hr,"Compile preview shader");return code;
}

}
ComPtr<ID3D11ShaderResourceView> upload_texture(ID3D11Device* device,const resources::Texture& texture){
    if(!device||!texture.width||!texture.height||std::uint64_t(texture.width)*texture.height*4!=texture.rgba.size())
        throw std::invalid_argument("Invalid texture upload");
    ComPtr<ID3D11ShaderResourceView> srv;
    D3D11_TEXTURE2D_DESC texdesc{};texdesc.Width=texture.width;texdesc.Height=texture.height;texdesc.Usage=D3D11_USAGE_IMMUTABLE;
    texdesc.MipLevels=1;texdesc.ArraySize=1;texdesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;texdesc.SampleDesc.Count=1;
    texdesc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA pixels{};pixels.pSysMem=texture.rgba.data();pixels.SysMemPitch=texture.width*4;
    ComPtr<ID3D11Texture2D> diffuse;check(device->CreateTexture2D(&texdesc,&pixels,&diffuse),"Upload DDS top mip");
    check(device->CreateShaderResourceView(diffuse.Get(),nullptr,&srv),"Create texture view");
    return srv;
}
MeshDraw::MeshDraw(ID3D11Device* device,const resources::Mesh& mesh,const resources::Texture& texture)
    :MeshDraw(device,mesh,upload_texture(device,texture)){}
MeshDraw::MeshDraw(ID3D11Device* device,const resources::Mesh& mesh,ComPtr<ID3D11ShaderResourceView> texture)
    :srv_(std::move(texture)),vertices_(mesh.vertices.size()),indices_(mesh.indices.size()){
    if(!device||!srv_||!vertices_||!indices_||vertices_>65536||indices_>3000000)
        throw std::invalid_argument("Invalid mesh draw input");
    D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxAnisotropy=1;
    sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxLOD=D3D11_FLOAT32_MAX;
    check(device->CreateSamplerState(&sd,&sampler_),"Create sampler");
    const auto vs_code=compile("vs_main","vs_5_0"),ps_code=compile("ps_main","ps_5_0");
    check(device->CreateVertexShader(vs_code->GetBufferPointer(),vs_code->GetBufferSize(),nullptr,&vs_),"Create vertex shader");
    check(device->CreatePixelShader(ps_code->GetBufferPointer(),ps_code->GetBufferSize(),nullptr,&ps_),"Create pixel shader");
    const D3D11_INPUT_ELEMENT_DESC elements[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}};
    check(device->CreateInputLayout(elements,2,vs_code->GetBufferPointer(),vs_code->GetBufferSize(),&layout_),"Create input layout");
    auto buffer=[&](const void* data,UINT bytes,UINT binding){
        D3D11_BUFFER_DESC bd{};bd.ByteWidth=bytes;bd.Usage=D3D11_USAGE_IMMUTABLE;bd.BindFlags=binding;
        D3D11_SUBRESOURCE_DATA initial{};initial.pSysMem=data;
        ComPtr<ID3D11Buffer> result;check(device->CreateBuffer(&bd,&initial,&result),"Upload mesh buffer");return result;
    };
    D3D11_BUFFER_DESC dynamic{};dynamic.ByteWidth=static_cast<UINT>(vertices_*sizeof(ProjectedVertex));
    dynamic.Usage=D3D11_USAGE_DEFAULT;dynamic.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    check(device->CreateBuffer(&dynamic,nullptr,&vb_),"Create vertex buffer");
    ib_=buffer(mesh.indices.data(),static_cast<UINT>(mesh.indices.size()*sizeof(std::uint16_t)),D3D11_BIND_INDEX_BUFFER);
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
    check(device->CreateRasterizerState(&rd,&raster_),"Create raster state");

}
void MeshDraw::draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* rtv,ID3D11DepthStencilView* dsv,
                    UINT width,UINT height,std::span<const ProjectedVertex> vertices,bool clear_frame){
    if(!context||!rtv||!dsv||!width||!height||vertices.size()!=vertices_)throw std::invalid_argument("Invalid draw target");
    context->UpdateSubresource(vb_.Get(),0,nullptr,vertices.data(),0,0);
    ID3D11RenderTargetView* targets[]={rtv};
    context->OMSetRenderTargets(1,targets,dsv);
    if(clear_frame){
        const float clear[4]={0,0,0,1};
        context->ClearRenderTargetView(rtv,clear);
        context->ClearDepthStencilView(dsv,D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);
    }
    D3D11_VIEWPORT viewport{0,0,float(width),float(height),0,1};
    context->RSSetViewports(1,&viewport);context->RSSetState(raster_.Get());
    UINT stride=sizeof(ProjectedVertex),offset=0;ID3D11Buffer* buffers[]={vb_.Get()};
    context->IASetInputLayout(layout_.Get());context->IASetVertexBuffers(0,1,buffers,&stride,&offset);
    context->IASetIndexBuffer(ib_.Get(),DXGI_FORMAT_R16_UINT,0);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
    ID3D11ShaderResourceView* views[]={srv_.Get()};ID3D11SamplerState* samplers[]={sampler_.Get()};
    context->PSSetShaderResources(0,1,views);context->PSSetSamplers(0,1,samplers);
    context->DrawIndexed(static_cast<UINT>(indices_),0,0);

    context->OMSetRenderTargets(0,nullptr,nullptr);
}
}
