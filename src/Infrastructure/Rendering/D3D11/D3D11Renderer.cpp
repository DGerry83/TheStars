#include "TheStars/D3D11/D3D11Renderer.h"

#include "D3D11ResourceFactory.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <new>
#include <utility>

namespace TheStars
{
struct D3D11Renderer::Impl
{
    ID3D11Device* Device = nullptr;
    ID3D11DeviceContext* Context = nullptr;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> LinearSampler;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> PointSampler;
    Microsoft::WRL::ComPtr<ID3D11BlendState> AdditiveBlend;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> Rasterizer;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> DepthStencil;
    RenderStatistics Statistics{};
};

D3D11Renderer::D3D11Renderer(std::unique_ptr<Impl> impl) noexcept : Impl_(std::move(impl))
{
}

D3D11Renderer::~D3D11Renderer() = default;

Result<std::unique_ptr<D3D11Renderer>> D3D11Renderer::Create(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext)
{
    if (device == nullptr)
    {
        Error error(ErrorCode::InvalidInput, "D3D11Renderer::Create requires a non-null device");
        error.Field = "device";
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(error);
    }
    if (immediateContext == nullptr)
    {
        Error error(ErrorCode::InvalidInput, "D3D11Renderer::Create requires a non-null immediate context");
        error.Field = "immediateContext";
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(error);
    }
    if (immediateContext->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
    {
        Error error(ErrorCode::InvalidInput, "D3D11Renderer::Create requires an immediate context; deferred contexts are unsupported");
        error.Field = "immediateContext";
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(error);
    }

    Microsoft::WRL::ComPtr<ID3D11Device> contextDevice;
    immediateContext->GetDevice(contextDevice.GetAddressOf());
    if (contextDevice.Get() != device)
    {
        Error error(ErrorCode::InvalidInput, "D3D11Renderer::Create context belongs to a different device");
        error.Field = "immediateContext";
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(error);
    }

    try
    {
        auto impl = std::make_unique<Impl>();
        impl->Device = device;
        impl->Context = immediateContext;

        D3D11_SAMPLER_DESC linearSampler{};
        linearSampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        linearSampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        linearSampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        linearSampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        linearSampler.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        linearSampler.MaxLOD = D3D11_FLOAT32_MAX;
        auto linearSamplerResult = D3D11ResourceFactory::CreateSamplerState(
            device, linearSampler, "renderer.linearSampler");
        if (linearSamplerResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(linearSamplerResult.Error());
        }
        impl->LinearSampler = std::move(linearSamplerResult).Value();

        D3D11_SAMPLER_DESC pointSampler = linearSampler;
        pointSampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        auto pointSamplerResult = D3D11ResourceFactory::CreateSamplerState(
            device, pointSampler, "renderer.pointSampler");
        if (pointSamplerResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(pointSamplerResult.Error());
        }
        impl->PointSampler = std::move(pointSamplerResult).Value();

        D3D11_BLEND_DESC blend{};
        blend.AlphaToCoverageEnable = FALSE;
        blend.IndependentBlendEnable = FALSE;
        blend.RenderTarget[0].BlendEnable = TRUE;
        blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        blend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
        blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        auto blendResult = D3D11ResourceFactory::CreateBlendState(
            device, blend, "renderer.additiveBlend");
        if (blendResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(blendResult.Error());
        }
        impl->AdditiveBlend = std::move(blendResult).Value();

        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        auto rasterResult = D3D11ResourceFactory::CreateRasterizerState(
            device, raster, "renderer.rasterizerState");
        if (rasterResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(rasterResult.Error());
        }
        impl->Rasterizer = std::move(rasterResult).Value();

        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = FALSE;
        depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
        depth.StencilEnable = FALSE;
        depth.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
        depth.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
        depth.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        depth.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        depth.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        depth.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        depth.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        auto depthResult = D3D11ResourceFactory::CreateDepthStencilState(
            device, depth, "renderer.depthStencilState");
        if (depthResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(depthResult.Error());
        }
        impl->DepthStencil = std::move(depthResult).Value();

        return Result<std::unique_ptr<D3D11Renderer>>::Success(
            std::unique_ptr<D3D11Renderer>(new D3D11Renderer(std::move(impl))));
    }
    catch (const std::bad_alloc&)
    {
        Error error(ErrorCode::RenderInitializationFailed, "D3D11Renderer::Create failed to allocate renderer state");
        error.Field = "renderer";
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(error);
    }
}

RenderStatistics D3D11Renderer::GetStatistics() const noexcept
{
    return Impl_->Statistics;
}
}
