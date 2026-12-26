#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstddef>

namespace TheStars
{
class D3D11RenderStateScope
{
public:
    explicit D3D11RenderStateScope(ID3D11DeviceContext* context) noexcept;
    ~D3D11RenderStateScope() noexcept;

    D3D11RenderStateScope(const D3D11RenderStateScope&) = delete;
    D3D11RenderStateScope& operator=(const D3D11RenderStateScope&) = delete;
    D3D11RenderStateScope(D3D11RenderStateScope&&) = delete;
    D3D11RenderStateScope& operator=(D3D11RenderStateScope&&) = delete;

    void Restore() noexcept;

private:
    static constexpr std::size_t kMaxViewports = 16;
    static constexpr std::size_t kCapturedSrvSlots = 16;
    static constexpr std::size_t kCapturedCsUavSlots = 5;

    ID3D11DeviceContext* Context_ = nullptr;
    bool Restored_ = false;

    std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> Rtvs_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> Dsv_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> BlendState_;
    float BlendFactor_[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    UINT SampleMask_ = 0xFFFFFFFFU;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> DepthStencilState_;
    UINT StencilRef_ = 0;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> RasterizerState_;
    std::array<D3D11_VIEWPORT, kMaxViewports> Viewports_{};
    UINT ViewportCount_ = 0;

    Microsoft::WRL::ComPtr<ID3D11VertexShader> VertexShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> PixelShader_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> VsConstantBuffer_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> PsConstantBuffer_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> PsSampler0_;
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, kCapturedSrvSlots> VsSrvs_;
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, kCapturedSrvSlots> PsSrvs_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> ComputeShader_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> CsConstantBuffer_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CsSrv0_;
    std::array<Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView>, kCapturedCsUavSlots> CsUavs_;

    Microsoft::WRL::ComPtr<ID3D11InputLayout> InputLayout_;
    D3D11_PRIMITIVE_TOPOLOGY Topology_ = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    Microsoft::WRL::ComPtr<ID3D11Buffer> VertexBuffer0_;
    UINT VertexBufferStride_ = 0;
    UINT VertexBufferOffset_ = 0;
    Microsoft::WRL::ComPtr<ID3D11Buffer> IndexBuffer_;
    DXGI_FORMAT IndexFormat_ = DXGI_FORMAT_UNKNOWN;
    UINT IndexOffset_ = 0;
};
}
