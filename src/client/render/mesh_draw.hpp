#pragma once
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include "camera.hpp"
#include "texture.hpp"
#include <span>
namespace ep45::client::render {
void check(HRESULT,const char*);
Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> upload_texture(ID3D11Device*,const resources::Texture&);
class MeshDraw {
public:
    MeshDraw(ID3D11Device*,const resources::Mesh&,const resources::Texture&);
    MeshDraw(ID3D11Device*,const resources::Mesh&,Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>);
    void draw(ID3D11DeviceContext*,ID3D11RenderTargetView*,ID3D11DepthStencilView*,
              UINT width,UINT height,std::span<const ProjectedVertex> vertices,bool clear=true);
private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb_,ib_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    std::size_t vertices_=0,indices_=0;
};
}
