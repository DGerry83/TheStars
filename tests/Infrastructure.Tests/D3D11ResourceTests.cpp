#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderStatistics.h"
#include "TheStars/D3D11/RenderTarget.h"
#include "Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

int Failures = 0;
std::uint64_t Checks = 0;

void Check(bool condition, const std::string& label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

bool IsInvalidInputForStage(const Error& error, const char* stageName)
{
    return error.Code == ErrorCode::InvalidInput
        && error.Field.has_value() && *error.Field == stageName
        && !error.Message.empty();
}

LONG DeviceRefCount(ID3D11Device* device) noexcept
{
    const LONG afterAdd = device->AddRef();
    device->Release();
    return afterAdd - 1;
}

bool CreateWarpDevice(bool withDebug, ComPtr<ID3D11Device>& outDevice, ComPtr<ID3D11DeviceContext>& outContext)
{
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT
        | (withDebug ? D3D11_CREATE_DEVICE_DEBUG : 0U);
    D3D_FEATURE_LEVEL obtained = D3D_FEATURE_LEVEL_11_0;
    const HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_WARP,
        nullptr,
        flags,
        levels,
        1,
        D3D11_SDK_VERSION,
        outDevice.GetAddressOf(),
        &obtained,
        outContext.GetAddressOf());
    return SUCCEEDED(hr) && outDevice != nullptr && outContext != nullptr;
}

D3D11_BUFFER_DESC ConstantBufferDesc()
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = 256;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return desc;
}

D3D11_TEXTURE2D_DESC ColorTextureDesc(UINT bindFlags)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = 64;
    desc.Height = 64;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = bindFlags;
    return desc;
}

D3D11_SAMPLER_DESC LinearSamplerDesc()
{
    D3D11_SAMPLER_DESC desc{};
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    desc.MaxLOD = D3D11_FLOAT32_MAX;
    return desc;
}

D3D11_BLEND_DESC AlphaBlendDesc()
{
    D3D11_BLEND_DESC desc{};
    desc.RenderTarget[0].BlendEnable = TRUE;
    desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    return desc;
}

D3D11_RASTERIZER_DESC SolidRasterDesc()
{
    D3D11_RASTERIZER_DESC desc{};
    desc.FillMode = D3D11_FILL_SOLID;
    desc.CullMode = D3D11_CULL_BACK;
    desc.DepthClipEnable = TRUE;
    return desc;
}

D3D11_DEPTH_STENCIL_DESC DepthDesc()
{
    D3D11_DEPTH_STENCIL_DESC desc{};
    desc.DepthEnable = TRUE;
    desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    desc.DepthFunc = D3D11_COMPARISON_LESS;
    desc.StencilEnable = FALSE;
    desc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    desc.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    desc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
    desc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    desc.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
    desc.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
    desc.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    desc.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    desc.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
    return desc;
}

template <typename T>
void ExpectInvalidStage(const Result<T>& result, const char* stageName, const std::string& label)
{
    Check(result.HasError() && !result.HasValue(), label + " returns error without value");
    if (result.HasError())
    {
        Check(IsInvalidInputForStage(result.Error(), stageName), label + " uses InvalidInput and exact stage Field");
    }
}

template <typename T>
void ExpectCreationFailureStage(const Result<T>& result, const char* stageName, const std::string& label)
{
    Check(result.HasError() && !result.HasValue(), label + " returns error without value");
    if (result.HasError())
    {
        const Error& error = result.Error();
        const bool hasFailedHr = error.PlatformCode.has_value()
            && FAILED(static_cast<HRESULT>(*error.PlatformCode));
        Check(error.Code == ErrorCode::RenderInitializationFailed && hasFailedHr
            && error.Field.has_value() && *error.Field == stageName,
            label + " uses RenderInitializationFailed, HRESULT PlatformCode and stage Field");
    }
}
}

static_assert(!std::is_copy_constructible_v<D3D11Renderer>);
static_assert(!std::is_copy_assignable_v<D3D11Renderer>);
static_assert(!std::is_move_constructible_v<D3D11Renderer>);
static_assert(!std::is_move_assignable_v<D3D11Renderer>);
static_assert(std::is_nothrow_destructible_v<D3D11Renderer>);
static_assert(!std::is_copy_constructible_v<std::unique_ptr<D3D11Renderer>>);

int main()
{
    Check(kRenderPassCount == 6, "kRenderPassCount is 6");
    Check(static_cast<std::size_t>(RenderPass::StarSplat) == 0, "StarSplat index 0");
    Check(static_cast<std::size_t>(RenderPass::BloomPrefilter) == 1, "BloomPrefilter index 1");
    Check(static_cast<std::size_t>(RenderPass::HorizontalBlur) == 2, "HorizontalBlur index 2");
    Check(static_cast<std::size_t>(RenderPass::VerticalBlur) == 3, "VerticalBlur index 3");
    Check(static_cast<std::size_t>(RenderPass::Upscale) == 4, "Upscale index 4");
    Check(static_cast<std::size_t>(RenderPass::Composite) == 5, "Composite index 5");

    RenderStatistics stats{};
    Check(!stats.FrameTimeValid && !stats.CpuGenerationTimeValid && !stats.GpuTotalTimeValid, "statistics default timing flags false");
    Check(!stats.CountsValid && !stats.HasGpuTimings(), "statistics default counts/gpu flags false");
    Check(stats.PassGpuTimeValid.size() == kRenderPassCount, "pass validity array fixed size");
    for (std::size_t i = 0; i < kRenderPassCount; ++i)
    {
        Check(!stats.PassGpuTimeValid[i] && stats.PassGpuTimeMs[i] == 0.0, "pass slot default invalid and zero");
    }
    RenderStatistics statsCopy = stats;
    Check(statsCopy == stats, "RenderStatistics equality default");
    statsCopy.PassGpuTimeValid[static_cast<std::size_t>(RenderPass::StarSplat)] = true;
    statsCopy.PassGpuTimeMs[0] = 1.25;
    Check(statsCopy != stats, "RenderStatistics inequality after pass change");
    Check(statsCopy.FramesPerSecond == 0.0, "FramesPerSecond default zero");

    int sentinel = 0;
    ID3D11RenderTargetView* fakeRtv = reinterpret_cast<ID3D11RenderTargetView*>(&sentinel);
    Check(!RenderTarget{}.IsValid(), "default RenderTarget invalid");
    Check(!RenderTarget{fakeRtv, 0, 64}.IsValid(), "RenderTarget zero width invalid");
    Check(!RenderTarget{fakeRtv, 64, 0}.IsValid(), "RenderTarget zero height invalid");
    Check(!RenderTarget{nullptr, 64, 64}.IsValid(), "RenderTarget null RTV invalid");
    const RenderTarget validTarget{fakeRtv, 640, 360};
    Check(validTarget.IsValid() && validTarget == RenderTarget{fakeRtv, 640, 360}, "RenderTarget valid value and equality");

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    bool warpDebug = CreateWarpDevice(true, device, context);
    if (!warpDebug)
    {
        device.Reset();
        context.Reset();
    }
    const bool warpCreated = warpDebug ? true : CreateWarpDevice(false, device, context);
    Check(warpCreated, "WARP FL11 device/context creation");
    Check(device != nullptr && context != nullptr, "WARP device/context non-null");
    if (device == nullptr || context == nullptr)
    {
        std::cerr << "Fatal: cannot create WARP device for D3D11ResourceTests\n";
        return 1;
    }
    Check(device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0, "WARP device feature level >= 11_0");
    Check(context->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE, "WARP context is immediate");

    {
        auto nullDeviceRenderer = D3D11Renderer::Create(nullptr, context.Get());
        Check(nullDeviceRenderer.HasError() && !nullDeviceRenderer.HasValue(), "renderer Create null device returns error");
        if (nullDeviceRenderer.HasError())
        {
            Check(IsInvalidInputForStage(nullDeviceRenderer.Error(), "device"), "renderer null device error code/field");
        }

        auto nullContextRenderer = D3D11Renderer::Create(device.Get(), nullptr);
        Check(nullContextRenderer.HasError(), "renderer Create null context returns error");
        if (nullContextRenderer.HasError())
        {
            Check(IsInvalidInputForStage(nullContextRenderer.Error(), "immediateContext"), "renderer null context error code/field");
        }

        ComPtr<ID3D11DeviceContext> deferred;
        if (SUCCEEDED(device->CreateDeferredContext(0, deferred.GetAddressOf())) && deferred != nullptr)
        {
            auto deferredResult = D3D11Renderer::Create(device.Get(), deferred.Get());
            Check(deferredResult.HasError(), "renderer Create rejects deferred context");
            if (deferredResult.HasError())
            {
                Check(IsInvalidInputForStage(deferredResult.Error(), "immediateContext"), "renderer deferred context error code/field");
            }
            deferred.Reset();
            context->Flush();
        }

        ComPtr<ID3D11Device> otherDevice;
        ComPtr<ID3D11DeviceContext> otherContext;
        Check(CreateWarpDevice(false, otherDevice, otherContext), "second WARP device for mismatch test");
        if (otherDevice != nullptr && otherContext != nullptr)
        {
            auto mismatchResult = D3D11Renderer::Create(device.Get(), otherContext.Get());
            Check(mismatchResult.HasError(), "renderer Create rejects context from another device");
            if (mismatchResult.HasError())
            {
                Check(IsInvalidInputForStage(mismatchResult.Error(), "immediateContext"), "renderer mismatched context error code/field");
            }
        }
        otherContext.Reset();
        otherDevice.Reset();

        context->Flush();
        const LONG beforeRendererRefs = DeviceRefCount(device.Get());
        for (int i = 0; i < 16; ++i)
        {
            {
                auto rendererResult = D3D11Renderer::Create(device.Get(), context.Get());
                Check(rendererResult.HasValue(), "renderer Create valid WARP device/context succeeds");
                if (rendererResult.HasValue())
                {
                    const std::unique_ptr<D3D11Renderer>& renderer = rendererResult.Value();
                    Check(renderer != nullptr, "renderer unique_ptr non-null");
                    if (renderer != nullptr)
                    {
                        Check(renderer->GetStatistics() == RenderStatistics{}, "renderer initial statistics default invalid snapshot");
                        Check(renderer->GetStatistics() == renderer->GetStatistics(), "GetStatistics repeatable value");
                    }
                }
            }
            context->Flush();
            Check(DeviceRefCount(device.Get()) == beforeRendererRefs, "renderer destroy restores device COM refcount");
        }
    }

    context->Flush();
    const LONG baselineDeviceRefs = DeviceRefCount(device.Get());

    {
        auto cb = D3D11ResourceFactory::CreateBuffer(device.Get(), ConstantBufferDesc(), nullptr, "buf.cb");
        Check(cb.HasValue() && cb.Value() != nullptr, "CreateBuffer default succeeds");
        D3D11_BUFFER_DESC cbDesc{};
        if (cb.HasValue() && cb.Value() != nullptr)
        {
            cb.Value()->GetDesc(&cbDesc);
            Check(cbDesc.ByteWidth == 256, "CreateBuffer ByteWidth matches desc");
            cb.Value().Reset();
            Check(cb.Value() == nullptr, "ComPtr Reset releases buffer once");
        }

        std::array<std::uint32_t, 512> initialWords{};
        for (std::size_t i = 0; i < initialWords.size(); ++i)
        {
            initialWords[i] = static_cast<std::uint32_t>(i * 7U);
        }
        D3D11_SUBRESOURCE_DATA subData{};
        subData.pSysMem = initialWords.data();
        auto initBuffer = D3D11ResourceFactory::CreateBuffer(device.Get(), ConstantBufferDesc(), &subData, "buf.initCb");
        Check(initBuffer.HasValue() && initBuffer.Value() != nullptr, "CreateBuffer with initial data succeeds");
        subData.pSysMem = nullptr;
        auto nullSysMemBuffer = D3D11ResourceFactory::CreateBuffer(device.Get(), ConstantBufferDesc(), &subData, "buf.badInit");
        Check(nullSysMemBuffer.HasError() && IsInvalidInputForStage(nullSysMemBuffer.Error(), "buf.badInit"), "CreateBuffer rejects null pSysMem initial data");

        auto structured = D3D11ResourceFactory::CreateStructuredBuffer(device.Get(), 16, 128, false, initialWords.data(), "buf.structured");
        Check(structured.HasValue() && structured.Value() != nullptr, "CreateStructuredBuffer with initial data succeeds");
        if (structured.HasValue() && structured.Value() != nullptr)
        {
            auto srv = D3D11ResourceFactory::CreateShaderResourceView(device.Get(), structured.Value().Get(), nullptr, "srv.structured");
            Check(srv.HasValue() && srv.Value() != nullptr, "CreateShaderResourceView default structured SRV succeeds");
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
            srvDesc.Format = DXGI_FORMAT_UNKNOWN;
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
            srvDesc.Buffer.NumElements = 128;
            auto explicitSrv = D3D11ResourceFactory::CreateShaderResourceView(device.Get(), structured.Value().Get(), &srvDesc, "srv.structuredExplicit");
            Check(explicitSrv.HasValue() && explicitSrv.Value() != nullptr, "CreateShaderResourceView explicit desc succeeds");
        }

        auto uavBuffer = D3D11ResourceFactory::CreateStructuredBuffer(device.Get(), 16, 64, true, nullptr, "buf.uavStructured");
        Check(uavBuffer.HasValue() && uavBuffer.Value() != nullptr, "CreateStructuredBuffer with UAV flag succeeds");
        if (uavBuffer.HasValue() && uavBuffer.Value() != nullptr)
        {
            D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
            uavDesc.Format = DXGI_FORMAT_UNKNOWN;
            uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
            uavDesc.Buffer.NumElements = 64;
            auto uav = D3D11ResourceFactory::CreateUnorderedAccessView(device.Get(), uavBuffer.Value().Get(), &uavDesc, "uav.buffer");
            Check(uav.HasValue() && uav.Value() != nullptr, "CreateUnorderedAccessView on structured buffer succeeds");
        }

        auto texture = D3D11ResourceFactory::CreateTexture2D(
            device.Get(), ColorTextureDesc(D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE), nullptr, "tex.color");
        Check(texture.HasValue() && texture.Value() != nullptr, "CreateTexture2D color texture succeeds");
        if (texture.HasValue() && texture.Value() != nullptr)
        {
            auto rtv = D3D11ResourceFactory::CreateRenderTargetView(device.Get(), texture.Value().Get(), nullptr, "rtv.color");
            auto srv = D3D11ResourceFactory::CreateShaderResourceView(device.Get(), texture.Value().Get(), nullptr, "srv.color");
            Check(rtv.HasValue() && rtv.Value() != nullptr, "CreateRenderTargetView on color texture succeeds");
            Check(srv.HasValue() && srv.Value() != nullptr, "CreateShaderResourceView on color texture succeeds");
            if (rtv.HasValue() && rtv.Value() != nullptr)
            {
                const RenderTarget nativeTarget{rtv.Value().Get(), 64, 64};
                Check(nativeTarget.IsValid(), "RenderTarget wraps native caller RTV valid");
            }
        }

        D3D11_TEXTURE2D_DESC floatDesc = ColorTextureDesc(D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE);
        floatDesc.Width = 32;
        floatDesc.Height = 32;
        floatDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        auto uavTex = D3D11ResourceFactory::CreateTexture2D(device.Get(), floatDesc, nullptr, "tex.uavFloat");
        Check(uavTex.HasValue() && uavTex.Value() != nullptr, "CreateTexture2D float UAV texture succeeds");
        if (uavTex.HasValue() && uavTex.Value() != nullptr)
        {
            auto uav = D3D11ResourceFactory::CreateUnorderedAccessView(device.Get(), uavTex.Value().Get(), nullptr, "uav.texture");
            Check(uav.HasValue() && uav.Value() != nullptr, "CreateUnorderedAccessView on texture succeeds");
        }

        auto blend = D3D11ResourceFactory::CreateBlendState(device.Get(), AlphaBlendDesc(), "state.blend");
        auto raster = D3D11ResourceFactory::CreateRasterizerState(device.Get(), SolidRasterDesc(), "state.raster");
        auto depth = D3D11ResourceFactory::CreateDepthStencilState(device.Get(), DepthDesc(), "state.depth");
        auto sampler = D3D11ResourceFactory::CreateSamplerState(device.Get(), LinearSamplerDesc(), "state.sampler");
        Check(blend.HasValue() && blend.Value() != nullptr, "CreateBlendState succeeds");
        Check(raster.HasValue() && raster.Value() != nullptr, "CreateRasterizerState succeeds");
        Check(depth.HasValue() && depth.Value() != nullptr, "CreateDepthStencilState succeeds");
        Check(sampler.HasValue() && sampler.Value() != nullptr, "CreateSamplerState succeeds");

        auto rtBundle = D3D11ResourceFactory::CreateRenderTargetTexture(device.Get(), 128, 64, DXGI_FORMAT_R11G11B10_FLOAT, 0, "bundle.hdr");
        Check(rtBundle.HasValue(), "CreateRenderTargetTexture composite succeeds");
        if (rtBundle.HasValue())
        {
            Check(rtBundle.Value().Texture != nullptr && rtBundle.Value().Rtv != nullptr && rtBundle.Value().Srv != nullptr, "CreateRenderTargetTexture all three handles non-null");
            D3D11_TEXTURE2D_DESC bundleDesc{};
            if (rtBundle.Value().Texture != nullptr)
            {
                rtBundle.Value().Texture->GetDesc(&bundleDesc);
                Check(bundleDesc.Width == 128 && bundleDesc.Height == 64 && bundleDesc.Format == DXGI_FORMAT_R11G11B10_FLOAT, "CreateRenderTargetTexture texture desc matches");
            }
        }
    }

    context->Flush();
    Check(DeviceRefCount(device.Get()) == baselineDeviceRefs, "representative valid creations release all handles at scope exit");

    const D3D11_BUFFER_DESC cbDesc = ConstantBufferDesc();
    const D3D11_TEXTURE2D_DESC texDesc = ColorTextureDesc(D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
    const D3D11_BLEND_DESC blendDesc = AlphaBlendDesc();
    const D3D11_RASTERIZER_DESC rasterDesc = SolidRasterDesc();
    const D3D11_DEPTH_STENCIL_DESC depthDesc = DepthDesc();
    const D3D11_SAMPLER_DESC samplerDesc = LinearSamplerDesc();
    // D3D11/WARP shader loaders may read fixed internal header/token blocks before rejecting
    // bad DXBC magic; back invalid bytecode with a full heap allocation so reads stay in bounds.
    const std::vector<std::uint8_t> badBytecode(8192, 0xFFU);
    D3D11_INPUT_ELEMENT_DESC element{};
    element.SemanticName = "POSITION";
    element.Format = DXGI_FORMAT_R32G32B32_FLOAT;
    element.InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;

    ExpectInvalidStage(D3D11ResourceFactory::CreateBuffer(nullptr, cbDesc, nullptr, "nd.buffer"), "nd.buffer", "null device CreateBuffer");
    ExpectInvalidStage(D3D11ResourceFactory::CreateStructuredBuffer(nullptr, 16, 4, false, nullptr, "nd.structured"), "nd.structured", "null device CreateStructuredBuffer");
    ExpectInvalidStage(D3D11ResourceFactory::CreateTexture2D(nullptr, texDesc, nullptr, "nd.texture"), "nd.texture", "null device CreateTexture2D");
    ExpectInvalidStage(D3D11ResourceFactory::CreateRenderTargetView(nullptr, nullptr, nullptr, "nd.rtv"), "nd.rtv", "null device CreateRenderTargetView");
    ExpectInvalidStage(D3D11ResourceFactory::CreateShaderResourceView(nullptr, nullptr, nullptr, "nd.srv"), "nd.srv", "null device CreateShaderResourceView");
    ExpectInvalidStage(D3D11ResourceFactory::CreateUnorderedAccessView(nullptr, nullptr, nullptr, "nd.uav"), "nd.uav", "null device CreateUnorderedAccessView");
    ExpectInvalidStage(D3D11ResourceFactory::CreateBlendState(nullptr, blendDesc, "nd.blend"), "nd.blend", "null device CreateBlendState");
    ExpectInvalidStage(D3D11ResourceFactory::CreateRasterizerState(nullptr, rasterDesc, "nd.raster"), "nd.raster", "null device CreateRasterizerState");
    ExpectInvalidStage(D3D11ResourceFactory::CreateDepthStencilState(nullptr, depthDesc, "nd.depth"), "nd.depth", "null device CreateDepthStencilState");
    ExpectInvalidStage(D3D11ResourceFactory::CreateSamplerState(nullptr, samplerDesc, "nd.sampler"), "nd.sampler", "null device CreateSamplerState");
    ExpectInvalidStage(D3D11ResourceFactory::CreateVertexShader(nullptr, badBytecode.data(), badBytecode.size(), "nd.vs"), "nd.vs", "null device CreateVertexShader");
    ExpectInvalidStage(D3D11ResourceFactory::CreatePixelShader(nullptr, badBytecode.data(), badBytecode.size(), "nd.ps"), "nd.ps", "null device CreatePixelShader");
    ExpectInvalidStage(D3D11ResourceFactory::CreateComputeShader(nullptr, badBytecode.data(), badBytecode.size(), "nd.cs"), "nd.cs", "null device CreateComputeShader");
    ExpectInvalidStage(D3D11ResourceFactory::CreateInputLayout(nullptr, badBytecode.data(), badBytecode.size(), &element, 1, "nd.layout"), "nd.layout", "null device CreateInputLayout");
    ExpectInvalidStage(D3D11ResourceFactory::CreateRenderTargetTexture(nullptr, 16, 16, DXGI_FORMAT_R8G8B8A8_UNORM, 0, "nd.bundle"), "nd.bundle", "null device CreateRenderTargetTexture");

    D3D11_BUFFER_DESC badBufferDesc = cbDesc;
    badBufferDesc.ByteWidth = 0;
    ExpectInvalidStage(D3D11ResourceFactory::CreateBuffer(device.Get(), badBufferDesc, nullptr, "bad.zeroByteWidth"), "bad.zeroByteWidth", "zero ByteWidth buffer");

    badBufferDesc = cbDesc;
    badBufferDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    badBufferDesc.StructureByteStride = 16;
    badBufferDesc.ByteWidth = 17;
    ExpectInvalidStage(D3D11ResourceFactory::CreateBuffer(device.Get(), badBufferDesc, nullptr, "bad.unalignedStructured"), "bad.unalignedStructured", "unaligned structured ByteWidth");
    ExpectInvalidStage(D3D11ResourceFactory::CreateStructuredBuffer(device.Get(), 0, 4, false, nullptr, "bad.zeroElementSize"), "bad.zeroElementSize", "zero element size structured buffer");
    ExpectInvalidStage(D3D11ResourceFactory::CreateStructuredBuffer(device.Get(), 16, 0, false, nullptr, "bad.zeroElementCount"), "bad.zeroElementCount", "zero element count structured buffer");
    ExpectInvalidStage(D3D11ResourceFactory::CreateStructuredBuffer(device.Get(), 1024, 0x01000000U, false, nullptr, "bad.overflowStructured"), "bad.overflowStructured", "overflow structured buffer byte size");

    D3D11_TEXTURE2D_DESC badTexDesc = texDesc;
    badTexDesc.Width = 0;
    ExpectInvalidStage(D3D11ResourceFactory::CreateTexture2D(device.Get(), badTexDesc, nullptr, "bad.zeroTexWidth"), "bad.zeroTexWidth", "zero width texture");
    badTexDesc = texDesc;
    badTexDesc.Height = 0;
    ExpectInvalidStage(D3D11ResourceFactory::CreateTexture2D(device.Get(), badTexDesc, nullptr, "bad.zeroTexHeight"), "bad.zeroTexHeight", "zero height texture");
    badTexDesc = texDesc;
    badTexDesc.SampleDesc.Count = 0;
    ExpectInvalidStage(D3D11ResourceFactory::CreateTexture2D(device.Get(), badTexDesc, nullptr, "bad.zeroSampleCount"), "bad.zeroSampleCount", "zero sample count texture");

    ExpectInvalidStage(D3D11ResourceFactory::CreateRenderTargetView(device.Get(), nullptr, nullptr, "bad.nullRtvResource"), "bad.nullRtvResource", "null RTV resource");
    ExpectInvalidStage(D3D11ResourceFactory::CreateShaderResourceView(device.Get(), nullptr, nullptr, "bad.nullSrvResource"), "bad.nullSrvResource", "null SRV resource");
    ExpectInvalidStage(D3D11ResourceFactory::CreateUnorderedAccessView(device.Get(), nullptr, nullptr, "bad.nullUavResource"), "bad.nullUavResource", "null UAV resource");
    ExpectInvalidStage(D3D11ResourceFactory::CreateVertexShader(device.Get(), nullptr, badBytecode.size(), "bad.nullVsBytes"), "bad.nullVsBytes", "null VS bytecode");
    ExpectInvalidStage(D3D11ResourceFactory::CreatePixelShader(device.Get(), badBytecode.data(), 0, "bad.zeroPsBytes"), "bad.zeroPsBytes", "zero PS bytecode size");
    ExpectInvalidStage(D3D11ResourceFactory::CreateComputeShader(device.Get(), nullptr, badBytecode.size(), "bad.nullCsBytes"), "bad.nullCsBytes", "null CS bytecode");
    ExpectInvalidStage(D3D11ResourceFactory::CreateComputeShader(device.Get(), badBytecode.data(), 0, "bad.zeroCsBytes"), "bad.zeroCsBytes", "zero CS bytecode size");
    ExpectInvalidStage(D3D11ResourceFactory::CreateInputLayout(device.Get(), badBytecode.data(), badBytecode.size(), nullptr, 1, "bad.nullElements"), "bad.nullElements", "null input elements");
    ExpectInvalidStage(D3D11ResourceFactory::CreateInputLayout(device.Get(), badBytecode.data(), badBytecode.size(), &element, 0, "bad.zeroElements"), "bad.zeroElements", "zero input element count");
    ExpectInvalidStage(D3D11ResourceFactory::CreateRenderTargetTexture(device.Get(), 0, 16, DXGI_FORMAT_R8G8B8A8_UNORM, 0, "bad.zeroBundleWidth"), "bad.zeroBundleWidth", "zero width composite RT bundle");

    {
        auto badVs = D3D11ResourceFactory::CreateVertexShader(device.Get(), badBytecode.data(), badBytecode.size(), "fail.vsBytecode");
        ExpectCreationFailureStage(badVs, "fail.vsBytecode", "real D3D11 invalid VS bytecode failure");
        auto badPs = D3D11ResourceFactory::CreatePixelShader(device.Get(), badBytecode.data(), badBytecode.size(), "fail.psBytecode");
        ExpectCreationFailureStage(badPs, "fail.psBytecode", "real D3D11 invalid PS bytecode failure");
        auto badCs = D3D11ResourceFactory::CreateComputeShader(device.Get(), badBytecode.data(), badBytecode.size(), "fail.csBytecode");
        ExpectCreationFailureStage(badCs, "fail.csBytecode", "real D3D11 invalid CS bytecode failure");
        auto badLayout = D3D11ResourceFactory::CreateInputLayout(device.Get(), badBytecode.data(), badBytecode.size(), &element, 1, "fail.inputLayout");
        ExpectCreationFailureStage(badLayout, "fail.inputLayout", "real D3D11 invalid input layout bytecode failure");

        auto tex = D3D11ResourceFactory::CreateTexture2D(device.Get(), texDesc, nullptr, "partial.texture");
        Check(tex.HasValue() && tex.Value() != nullptr, "partial rollback setup texture succeeds");
        if (tex.HasValue() && tex.Value() != nullptr)
        {
            D3D11_RENDER_TARGET_VIEW_DESC badRtvDesc{};
            badRtvDesc.Format = DXGI_FORMAT_D32_FLOAT;
            badRtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            auto badRtv = D3D11ResourceFactory::CreateRenderTargetView(device.Get(), tex.Value().Get(), &badRtvDesc, "partial.badRtvFormat");
            ExpectCreationFailureStage(badRtv, "partial.badRtvFormat", "incompatible RTV format failure");
            Check(tex.Value() != nullptr, "texture handle remains valid after failed sibling view creation");
        }
    }

    context->Flush();
    Check(DeviceRefCount(device.Get()) == baselineDeviceRefs, "failed partial creations restore device COM refcount");

    auto typelessBundle = D3D11ResourceFactory::CreateRenderTargetTexture(
        device.Get(), 32, 32, DXGI_FORMAT_R32_TYPELESS, 0, "rollbackTypeless");
    Check(typelessBundle.HasError(), "typeless composite RT bundle fails cleanly");
    std::string typelessStageField = "<no-field>";
    if (typelessBundle.HasError())
    {
        Check(!typelessBundle.HasValue(), "failed composite RT bundle has no value");
        if (typelessBundle.Error().Field.has_value())
        {
            typelessStageField = *typelessBundle.Error().Field;
        }
        Check(typelessBundle.Error().Code == ErrorCode::RenderInitializationFailed,
            "typeless composite failure uses RenderInitializationFailed");
        Check(typelessStageField == "rollbackTypeless.rtv",
            "typeless composite fails at named rtv stage after texture creation");
    }

    int minRefDuringLoop = baselineDeviceRefs;
    int maxRefDuringLoop = baselineDeviceRefs;
    int refMismatchIterations = 0;
    for (int iteration = 0; iteration < 50; ++iteration)
    {
        {
            auto bundle = D3D11ResourceFactory::CreateRenderTargetTexture(device.Get(), 64, 64, DXGI_FORMAT_R8G8B8A8_UNORM, 0, "loop.bundle");
            auto sb = D3D11ResourceFactory::CreateStructuredBuffer(device.Get(), 16, 32, false, nullptr, "loop.structured");
            auto blend = D3D11ResourceFactory::CreateBlendState(device.Get(), AlphaBlendDesc(), "loop.blend");
            auto renderer = D3D11Renderer::Create(device.Get(), context.Get());
            Check(bundle.HasValue() && sb.HasValue() && blend.HasValue() && renderer.HasValue(), "loop iteration resources created");

            auto failedTypeless = D3D11ResourceFactory::CreateRenderTargetTexture(device.Get(), 16, 16, DXGI_FORMAT_R32_TYPELESS, 0, "loop.rollbackTypeless");
            auto failedVs = D3D11ResourceFactory::CreateVertexShader(device.Get(), badBytecode.data(), badBytecode.size(), "loop.failVs");
            Check(failedTypeless.HasError() && failedVs.HasError(), "loop forced failures return errors");
            Check(failedTypeless.HasError() && failedTypeless.Error().Field.has_value()
                && *failedTypeless.Error().Field == "loop.rollbackTypeless.rtv",
                "loop mid-chain failure occurs at named rtv stage for rollback");
        }
        context->Flush();
        const LONG refNow = DeviceRefCount(device.Get());
        minRefDuringLoop = (refNow < minRefDuringLoop) ? refNow : minRefDuringLoop;
        maxRefDuringLoop = (refNow > maxRefDuringLoop) ? refNow : maxRefDuringLoop;
        if (refNow != baselineDeviceRefs)
        {
            ++refMismatchIterations;
        }
    }
    Check(refMismatchIterations == 0, "50 create/fail/teardown cycles return to baseline device COM refcount every iteration");

    context->Flush();
    const LONG finalDeviceRefs = DeviceRefCount(device.Get());
    Check(finalDeviceRefs == baselineDeviceRefs, "final device COM refcount equals baseline");

    std::cout << "D3D11ResourceTests: checks=" << Checks
              << " failures=" << Failures
              << " warpDebug=" << (warpDebug ? 1 : 0)
              << " deviceRefBaseline=" << baselineDeviceRefs
              << " deviceRefFinal=" << finalDeviceRefs
              << " loopMinRef=" << minRefDuringLoop
              << " loopMaxRef=" << maxRefDuringLoop
              << " refMismatchIterations=" << refMismatchIterations
              << " typelessStageField=" << typelessStageField << '\n';

    if (Failures != 0)
    {
        return 1;
    }
    return 0;
}
