#pragma once

#include "TheStars/Core/Result.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>

namespace TheStars
{
// Build-tree-only caller-owned fault context for internal fault injection (no global state).
// Ordinal counters advance only on real underlying D3D11 creation calls attempted by factory.
struct D3D11FaultContext
{
    std::uint32_t FactoryFailOnCall = 0;
    long FactoryFailureHresult = static_cast<long>(0x80004005u); // E_FAIL
    bool FactoryFailAfterCreate = false;
    std::uint32_t FactoryCalls = 0;

    std::uint32_t CbMapFailOnCall = 0;
    long CbMapFailureHresult = static_cast<long>(0x80004005u); // E_FAIL
    std::uint32_t CbMapCalls = 0;

    std::uint32_t StagingMapFailOnCall = 0;
    long StagingMapFailureHresult = static_cast<long>(0x80004005u); // E_FAIL
    std::uint32_t StagingMapCalls = 0;
};

struct RenderTargetTextureResources
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> Texture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> Rtv;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> Srv;
};

class D3D11ResourceFactory
{
public:
    static Result<Microsoft::WRL::ComPtr<ID3D11Buffer>> CreateBuffer(
        ID3D11Device* device,
        const D3D11_BUFFER_DESC& desc,
        const D3D11_SUBRESOURCE_DATA* initialData,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11Buffer>> CreateStructuredBuffer(
        ID3D11Device* device,
        std::uint32_t elementSize,
        std::uint32_t elementCount,
        bool withUnorderedAccess,
        const void* initialData,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11Texture2D>> CreateTexture2D(
        ID3D11Device* device,
        const D3D11_TEXTURE2D_DESC& desc,
        const D3D11_SUBRESOURCE_DATA* initialData,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>> CreateRenderTargetView(
        ID3D11Device* device,
        ID3D11Resource* resource,
        const D3D11_RENDER_TARGET_VIEW_DESC* desc,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> CreateShaderResourceView(
        ID3D11Device* device,
        ID3D11Resource* resource,
        const D3D11_SHADER_RESOURCE_VIEW_DESC* desc,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView>> CreateUnorderedAccessView(
        ID3D11Device* device,
        ID3D11Resource* resource,
        const D3D11_UNORDERED_ACCESS_VIEW_DESC* desc,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11BlendState>> CreateBlendState(
        ID3D11Device* device,
        const D3D11_BLEND_DESC& desc,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11RasterizerState>> CreateRasterizerState(
        ID3D11Device* device,
        const D3D11_RASTERIZER_DESC& desc,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11DepthStencilState>> CreateDepthStencilState(
        ID3D11Device* device,
        const D3D11_DEPTH_STENCIL_DESC& desc,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11SamplerState>> CreateSamplerState(
        ID3D11Device* device,
        const D3D11_SAMPLER_DESC& desc,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11VertexShader>> CreateVertexShader(
        ID3D11Device* device,
        const void* bytecode,
        std::size_t bytecodeSize,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11PixelShader>> CreatePixelShader(
        ID3D11Device* device,
        const void* bytecode,
        std::size_t bytecodeSize,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11ComputeShader>> CreateComputeShader(
        ID3D11Device* device,
        const void* bytecode,
        std::size_t bytecodeSize,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<Microsoft::WRL::ComPtr<ID3D11InputLayout>> CreateInputLayout(
        ID3D11Device* device,
        const void* shaderBytecode,
        std::size_t shaderBytecodeSize,
        const D3D11_INPUT_ELEMENT_DESC* elements,
        std::size_t elementCount,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);

    static Result<RenderTargetTextureResources> CreateRenderTargetTexture(
        ID3D11Device* device,
        std::uint32_t width,
        std::uint32_t height,
        DXGI_FORMAT format,
        UINT extraBindFlags,
        const char* stageName,
        D3D11FaultContext* faultContext = nullptr);
};
}
