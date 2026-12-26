#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderStatistics.h"
#include "TheStars/D3D11/RenderTarget.h"

#include "Core/Rendering/CoordinateTransform.h"
#include "Core/Rendering/StarProjection.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Rendering/D3D11/D3D11RenderStateScope.h"
#include "Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h"
#include "Infrastructure/Rendering/RendererStatisticsSource.h"
#include "Application/Performance/BenchmarkRunner.h"
#include "Application/Performance/IClock.h"
#include "Infrastructure/Timing/SystemClock.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/StarRecord.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace
{
thread_local bool TCountAllocations = false;
thread_local std::size_t TAllocationCount = 0;
}

void* operator new(std::size_t size)
{
    if (void* p = std::malloc(size == 0 ? 1 : size))
    {
        if (TCountAllocations)
        {
            ++TAllocationCount;
        }
        return p;
    }
    throw std::bad_alloc();
}

void* operator new[](std::size_t size)
{
    return operator new(size);
}

void operator delete(void* p) noexcept
{
    std::free(p);
}

void operator delete[](void* p) noexcept
{
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept
{
    std::free(p);
}

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

int Failures = 0;
std::uint64_t Checks = 0;

void Check(bool condition, const char* label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

void CheckNear(double actual, double expected, double tolerance, const char* label)
{
    ++Checks;
    if (!std::isfinite(actual) || std::fabs(actual - expected) > tolerance)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << " actual=" << actual << " expected=" << expected
                  << " tol=" << tolerance << '\n';
    }
}

bool NearVec(const Vector3& a, const Vector3& b, float tol)
{
    return std::fabs(a.X - b.X) <= tol && std::fabs(a.Y - b.Y) <= tol && std::fabs(a.Z - b.Z) <= tol;
}

Vector3 NormalizedVec(float x, float y, float z)
{
    auto norm = Vector3{x, y, z}.Normalized();
    return norm.value_or(Vector3{0.0F, 0.0F, 1.0F});
}

StarRecord MakeStar(std::uint64_t id, Vector3 dir, float magnitude, Color3 color, bool hero = false)
{
    StarRecord star{};
    star.Id = SourceRecordId{CatalogOrigin::Synthetic, id};
    star.DistancePc = std::nullopt;
    star.SpectralType = SpectralType::G;
    star.Flags = hero ? StarFlags::Hero : StarFlags::None;
    star.Direction = dir;
    star.ApparentMagnitude = magnitude;
    star.Color = color;
    star.TemperatureK = 5778.0F;
    return star;
}

Catalog MakeCatalog(const std::vector<StarRecord>& stars, EulerDegrees rotation = {})
{
    CatalogMetadata meta{};
    meta.Origin = CatalogOrigin::Synthetic;
    meta.Rotation = rotation;
    meta.HeroCount = 0;
    for (const StarRecord& star : stars)
    {
        if (star.IsHero())
        {
            meta.HeroCount += 1;
        }
    }
    return Catalog(CatalogId{11, 22}, meta, stars);
}

RenderSettings BaseSettings()
{
    RenderSettings s{};
    s.Exposure = 0.0F;
    s.SizeMode = StarSizeMode::Legacy;
    s.LegacyPixelSigma = 1.5F;
    s.AngularSigma = 1.0F;
    s.Tonemapping = ToneMapping::Off;
    s.Output = OutputTransform::Linear;
    s.Bloom = BloomMode::Classic;
    s.BloomIntensity = 0.0F;
    return s;
}

struct RenderTargetFixture
{
    ComPtr<ID3D11Texture2D> Texture;
    ComPtr<ID3D11RenderTargetView> Rtv;
    ComPtr<ID3D11Texture2D> Staging;
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
};

bool CreateRenderTargetFixture(
    ID3D11Device* device, std::uint32_t width, std::uint32_t height, RenderTargetFixture& out)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;

    auto tex = D3D11ResourceFactory::CreateTexture2D(device, desc, nullptr, "test.rtTexture");
    if (!tex.HasValue() || tex.Value() == nullptr)
    {
        return false;
    }
    auto rtv = D3D11ResourceFactory::CreateRenderTargetView(device, tex.Value().Get(), nullptr, "test.rtv");
    if (!rtv.HasValue() || rtv.Value() == nullptr)
    {
        return false;
    }

    D3D11_TEXTURE2D_DESC stagingDesc = desc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    auto staging = D3D11ResourceFactory::CreateTexture2D(device, stagingDesc, nullptr, "test.staging");
    if (!staging.HasValue() || staging.Value() == nullptr)
    {
        return false;
    }

    out.Texture = std::move(tex).Value();
    out.Rtv = std::move(rtv).Value();
    out.Staging = std::move(staging).Value();
    out.Width = width;
    out.Height = height;
    return true;
}

void ClearTarget(ID3D11DeviceContext* context, const RenderTargetFixture& rt, const float (&color)[4])
{
    context->ClearRenderTargetView(rt.Rtv.Get(), color);
}

bool ReadTargetPixels(
    ID3D11DeviceContext* context, const RenderTargetFixture& rt, std::vector<float>& outPixels)
{
    outPixels.resize(static_cast<std::size_t>(rt.Width) * rt.Height * 4);
    context->CopyResource(rt.Staging.Get(), rt.Texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = context->Map(rt.Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr) || mapped.pData == nullptr)
    {
        return false;
    }
    const std::size_t rowBytes = static_cast<std::size_t>(rt.Width) * 4 * sizeof(float);
    for (std::uint32_t y = 0; y < rt.Height; ++y)
    {
        const auto* src = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
        auto* dst = reinterpret_cast<std::uint8_t*>(outPixels.data()) + y * rowBytes;
        std::memcpy(dst, src, rowBytes);
    }
    context->Unmap(rt.Staging.Get(), 0);
    return true;
}

struct Moments
{
    double SumR = 0.0;
    double SumG = 0.0;
    double SumB = 0.0;
    double MeanX = 0.0;
    double MeanY = 0.0;
    double VarianceX = 0.0;
    double VarianceY = 0.0;
};

Moments ComputeMoments(const std::vector<float>& pixels, std::uint32_t width, std::uint32_t height,
    const float (&bg)[4], bool subtractBackground)
{
    Moments m{};
    double weightSum = 0.0;
    double weightedX = 0.0;
    double weightedY = 0.0;
    for (std::uint32_t y = 0; y < height; ++y)
    {
        for (std::uint32_t x = 0; x < width; ++x)
        {
            const std::size_t idx = (static_cast<std::size_t>(y) * width + x) * 4;
            const double r = pixels[idx] - (subtractBackground ? bg[0] : 0.0f);
            const double g = pixels[idx + 1] - (subtractBackground ? bg[1] : 0.0f);
            const double b = pixels[idx + 2] - (subtractBackground ? bg[2] : 0.0f);
            const double w = r + g + b;
            m.SumR += r;
            m.SumG += g;
            m.SumB += b;
            const double px = static_cast<double>(x) + 0.5;
            const double py = static_cast<double>(y) + 0.5;
            weightSum += w;
            weightedX += w * px;
            weightedY += w * py;
        }
    }
    if (weightSum > 0.0)
    {
        m.MeanX = weightedX / weightSum;
        m.MeanY = weightedY / weightSum;
        double varX = 0.0;
        double varY = 0.0;
        for (std::uint32_t y = 0; y < height; ++y)
        {
            for (std::uint32_t x = 0; x < width; ++x)
            {
                const std::size_t idx = (static_cast<std::size_t>(y) * width + x) * 4;
                const double w = (pixels[idx] - (subtractBackground ? bg[0] : 0.0f))
                    + (pixels[idx + 1] - (subtractBackground ? bg[1] : 0.0f))
                    + (pixels[idx + 2] - (subtractBackground ? bg[2] : 0.0f));
                const double dx = static_cast<double>(x) + 0.5 - m.MeanX;
                const double dy = static_cast<double>(y) + 0.5 - m.MeanY;
                varX += w * dx * dx;
                varY += w * dy * dy;
            }
        }
        m.VarianceX = varX / weightSum;
        m.VarianceY = varY / weightSum;
    }
    return m;
}

float PeakContribution(const std::vector<float>& pixels, const float (&bg)[4])
{
    float peak = 0.0F;
    for (std::size_t i = 0; i < pixels.size(); i += 4)
    {
        const float v = (pixels[i] - bg[0]) + (pixels[i + 1] - bg[1]) + (pixels[i + 2] - bg[2]);
        if (v > peak)
        {
            peak = v;
        }
    }
    return peak;
}

struct StateSnapshot
{
    std::array<ComPtr<ID3D11RenderTargetView>, 8> Rtvs;
    ComPtr<ID3D11DepthStencilView> Dsv;
    ComPtr<ID3D11BlendState> Blend;
    std::array<float, 4> Factor{};
    UINT Mask = 0;
    ComPtr<ID3D11DepthStencilState> Depth;
    UINT StencilRef = 0;
    ComPtr<ID3D11RasterizerState> Raster;
    std::array<D3D11_VIEWPORT, 16> Viewports{};
    UINT ViewportCount = 0;
    ComPtr<ID3D11VertexShader> Vs;
    ComPtr<ID3D11PixelShader> Ps;
    ComPtr<ID3D11Buffer> VsCb0;
    ComPtr<ID3D11Buffer> PsCb0;
    ComPtr<ID3D11SamplerState> PsSampler0;
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> VsSrvs;
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> PsSrvs;
    ComPtr<ID3D11InputLayout> Layout;
    D3D11_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ComPtr<ID3D11Buffer> Vb0;
    UINT VbStride = 0;
    UINT VbOffset = 0;
    ComPtr<ID3D11Buffer> Ib;
    DXGI_FORMAT IbFormat = DXGI_FORMAT_UNKNOWN;
    UINT IbOffset = 0;

    void Capture(ID3D11DeviceContext* context)
    {
        ID3D11RenderTargetView* rtvs[8] = {};
        ID3D11DepthStencilView* dsv = nullptr;
        context->OMGetRenderTargets(8, rtvs, &dsv);
        for (std::size_t i = 0; i < Rtvs.size(); ++i) Rtvs[i].Attach(rtvs[i]);
        Dsv.Attach(dsv);
        Blend.Reset();
        context->OMGetBlendState(Blend.GetAddressOf(), Factor.data(), &Mask);
        Depth.Reset();
        context->OMGetDepthStencilState(Depth.GetAddressOf(), &StencilRef);
        Raster.Reset();
        context->RSGetState(Raster.GetAddressOf());
        ViewportCount = 16;
        context->RSGetViewports(&ViewportCount, Viewports.data());
        Vs.Reset();
        Ps.Reset();
        UINT classCount = 0;
        context->VSGetShader(Vs.GetAddressOf(), nullptr, &classCount);
        context->PSGetShader(Ps.GetAddressOf(), nullptr, &classCount);
        VsCb0.Reset();
        context->VSGetConstantBuffers(0, 1, VsCb0.ReleaseAndGetAddressOf());
        PsCb0.Reset();
        context->PSGetConstantBuffers(0, 1, PsCb0.ReleaseAndGetAddressOf());
        PsSampler0.Reset();
        context->PSGetSamplers(0, 1, PsSampler0.ReleaseAndGetAddressOf());
        ID3D11ShaderResourceView* vsSrvs[16] = {};
        ID3D11ShaderResourceView* psSrvs[16] = {};
        context->VSGetShaderResources(0, 16, vsSrvs);
        context->PSGetShaderResources(0, 16, psSrvs);
        for (std::size_t i = 0; i < 16; ++i)
        {
            VsSrvs[i].Attach(vsSrvs[i]);
            PsSrvs[i].Attach(psSrvs[i]);
        }
        Layout.Reset();
        context->IAGetInputLayout(Layout.GetAddressOf());
        context->IAGetPrimitiveTopology(&Topology);
        Vb0.Reset();
        context->IAGetVertexBuffers(0, 1, Vb0.ReleaseAndGetAddressOf(), &VbStride, &VbOffset);
        Ib.Reset();
        context->IAGetIndexBuffer(Ib.ReleaseAndGetAddressOf(), &IbFormat, &IbOffset);
    }
};

bool StatesMatch(const StateSnapshot& a, const StateSnapshot& b)
{
    for (std::size_t i = 0; i < 8; ++i) if (a.Rtvs[i].Get() != b.Rtvs[i].Get()) return false;
    if (a.Dsv.Get() != b.Dsv.Get()) return false;
    if (a.Blend.Get() != b.Blend.Get() || a.Mask != b.Mask) return false;
    for (int i = 0; i < 4; ++i) if (a.Factor[i] != b.Factor[i]) return false;
    if (a.Depth.Get() != b.Depth.Get() || a.StencilRef != b.StencilRef) return false;
    if (a.Raster.Get() != b.Raster.Get()) return false;
    if (a.ViewportCount != b.ViewportCount) return false;
    for (UINT i = 0; i < a.ViewportCount; ++i)
    {
        if (a.Viewports[i].TopLeftX != b.Viewports[i].TopLeftX
            || a.Viewports[i].TopLeftY != b.Viewports[i].TopLeftY
            || a.Viewports[i].Width != b.Viewports[i].Width
            || a.Viewports[i].Height != b.Viewports[i].Height
            || a.Viewports[i].MinDepth != b.Viewports[i].MinDepth
            || a.Viewports[i].MaxDepth != b.Viewports[i].MaxDepth)
        {
            return false;
        }
    }
    if (a.Vs.Get() != b.Vs.Get() || a.Ps.Get() != b.Ps.Get() || a.VsCb0.Get() != b.VsCb0.Get()) return false;
    if (a.PsCb0.Get() != b.PsCb0.Get() || a.PsSampler0.Get() != b.PsSampler0.Get()) return false;
    for (std::size_t i = 0; i < 16; ++i)
    {
        if (a.VsSrvs[i].Get() != b.VsSrvs[i].Get()) return false;
        if (a.PsSrvs[i].Get() != b.PsSrvs[i].Get()) return false;
    }
    if (a.Layout.Get() != b.Layout.Get() || a.Topology != b.Topology) return false;
    if (a.Vb0.Get() != b.Vb0.Get() || a.VbStride != b.VbStride || a.VbOffset != b.VbOffset) return false;
    if (a.Ib.Get() != b.Ib.Get() || a.IbFormat != b.IbFormat || a.IbOffset != b.IbOffset) return false;
    return true;
}

struct PoisonResources
{
    RenderTargetFixture RtA;
    RenderTargetFixture RtB;
    ComPtr<ID3D11Texture2D> DepthTexture;
    ComPtr<ID3D11DepthStencilView> Dsv;
    ComPtr<ID3D11BlendState> Blend;
    ComPtr<ID3D11DepthStencilState> Depth;
    ComPtr<ID3D11RasterizerState> Raster;
    ComPtr<ID3D11Buffer> Vb;
    ComPtr<ID3D11Buffer> Ib;
    ComPtr<ID3D11Buffer> Cb;
    ComPtr<ID3D11Buffer> PsCb;
    ComPtr<ID3D11SamplerState> Sampler;
    ComPtr<ID3D11Texture2D> SrvTex1;
    ComPtr<ID3D11Texture2D> SrvTex2;
    ComPtr<ID3D11ShaderResourceView> Srv1;
    ComPtr<ID3D11ShaderResourceView> Srv2;
};

bool BuildPoisonResources(ID3D11Device* device, PoisonResources& p)
{
    if (!CreateRenderTargetFixture(device, 32, 32, p.RtA) || !CreateRenderTargetFixture(device, 32, 32, p.RtB))
    {
        return false;
    }

    D3D11_TEXTURE2D_DESC depthDesc{};
    depthDesc.Width = 32;
    depthDesc.Height = 32;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Usage = D3D11_USAGE_DEFAULT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    auto depthTex = D3D11ResourceFactory::CreateTexture2D(device, depthDesc, nullptr, "poison.depthTex");
    if (!depthTex.HasValue()) return false;
    p.DepthTexture = std::move(depthTex).Value();
    if (FAILED(device->CreateDepthStencilView(p.DepthTexture.Get(), nullptr, p.Dsv.GetAddressOf()))) return false;

    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
    auto blend = D3D11ResourceFactory::CreateBlendState(device, blendDesc, "poison.blend");
    if (!blend.HasValue()) return false;
    p.Blend = std::move(blend).Value();

    D3D11_DEPTH_STENCIL_DESC dsDesc{};
    dsDesc.DepthEnable = TRUE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    dsDesc.StencilEnable = TRUE;
    dsDesc.StencilReadMask = 0xAA;
    dsDesc.StencilWriteMask = 0x55;
    dsDesc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_REPLACE;
    dsDesc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    dsDesc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_INVERT;
    dsDesc.FrontFace.StencilFunc = D3D11_COMPARISON_LESS;
    dsDesc.BackFace = dsDesc.FrontFace;
    auto depth = D3D11ResourceFactory::CreateDepthStencilState(device, dsDesc, "poison.ds");
    if (!depth.HasValue()) return false;
    p.Depth = std::move(depth).Value();

    D3D11_RASTERIZER_DESC rsDesc{};
    rsDesc.FillMode = D3D11_FILL_WIREFRAME;
    rsDesc.CullMode = D3D11_CULL_FRONT;
    rsDesc.FrontCounterClockwise = TRUE;
    rsDesc.DepthClipEnable = FALSE;
    rsDesc.ScissorEnable = FALSE;
    auto raster = D3D11ResourceFactory::CreateRasterizerState(device, rsDesc, "poison.rs");
    if (!raster.HasValue()) return false;
    p.Raster = std::move(raster).Value();

    D3D11_BUFFER_DESC bufDesc{};
    bufDesc.ByteWidth = 256;
    bufDesc.Usage = D3D11_USAGE_DEFAULT;
    bufDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER;
    auto buf = D3D11ResourceFactory::CreateBuffer(device, bufDesc, nullptr, "poison.vb");
    if (!buf.HasValue()) return false;
    p.Vb = std::move(buf).Value();
    p.Ib = p.Vb;

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = 64;
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    auto cb = D3D11ResourceFactory::CreateBuffer(device, cbDesc, nullptr, "poison.cb");
    if (!cb.HasValue()) return false;
    p.Cb = std::move(cb).Value();

    auto psCb = D3D11ResourceFactory::CreateBuffer(device, cbDesc, nullptr, "poison.psCb");
    if (!psCb.HasValue()) return false;
    p.PsCb = std::move(psCb).Value();

    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    auto sampler = D3D11ResourceFactory::CreateSamplerState(device, samplerDesc, "poison.psSampler");
    if (!sampler.HasValue()) return false;
    p.Sampler = std::move(sampler).Value();

    D3D11_TEXTURE2D_DESC srvTexDesc{};
    srvTexDesc.Width = 16;
    srvTexDesc.Height = 16;
    srvTexDesc.MipLevels = 1;
    srvTexDesc.ArraySize = 1;
    srvTexDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srvTexDesc.SampleDesc.Count = 1;
    srvTexDesc.Usage = D3D11_USAGE_DEFAULT;
    srvTexDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    auto st1 = D3D11ResourceFactory::CreateTexture2D(device, srvTexDesc, nullptr, "poison.srvTex1");
    auto st2 = D3D11ResourceFactory::CreateTexture2D(device, srvTexDesc, nullptr, "poison.srvTex2");
    if (!st1.HasValue() || !st2.HasValue()) return false;
    p.SrvTex1 = std::move(st1).Value();
    p.SrvTex2 = std::move(st2).Value();

    auto srv1 = D3D11ResourceFactory::CreateShaderResourceView(device, p.SrvTex1.Get(), nullptr, "poison.srv1");
    auto srv2 = D3D11ResourceFactory::CreateShaderResourceView(device, p.SrvTex2.Get(), nullptr, "poison.srv2");
    if (!srv1.HasValue() || !srv2.HasValue()) return false;
    p.Srv1 = std::move(srv1).Value();
    p.Srv2 = std::move(srv2).Value();
    return true;
}

void ApplyPoisonState(ID3D11DeviceContext* context, const PoisonResources& p)
{
    ID3D11RenderTargetView* rtvs[8] = {};
    for (int i = 0; i < 8; ++i) rtvs[i] = (i % 2 == 0) ? p.RtA.Rtv.Get() : p.RtB.Rtv.Get();
    context->OMSetRenderTargets(8, rtvs, p.Dsv.Get());

    const float factor[4] = {0.125F, 0.25F, 0.5F, 0.75F};
    context->OMSetBlendState(p.Blend.Get(), factor, 0x0F0F0F0FU);
    context->OMSetDepthStencilState(p.Depth.Get(), 7);
    context->RSSetState(p.Raster.Get());

    D3D11_VIEWPORT vps[2] = {
        {13.5F, 27.25F, 333.0F, 222.0F, 0.25F, 0.75F},
        {4.0F, 8.0F, 111.0F, 55.0F, 0.1F, 0.6F}};
    context->RSSetViewports(2, vps);

    context->VSSetShader(nullptr, nullptr, 0);
    context->PSSetShader(nullptr, nullptr, 0);
    ID3D11Buffer* cb = p.Cb.Get();
    context->VSSetConstantBuffers(0, 1, &cb);
    ID3D11Buffer* psCb = p.PsCb.Get();
    context->PSSetConstantBuffers(0, 1, &psCb);
    ID3D11SamplerState* psSampler = p.Sampler.Get();
    context->PSSetSamplers(0, 1, &psSampler);

    ID3D11ShaderResourceView* srvs[16] = {};
    for (int i = 0; i < 16; ++i) srvs[i] = (i % 2 == 0) ? p.Srv1.Get() : p.Srv2.Get();
    context->VSSetShaderResources(0, 16, srvs);
    context->PSSetShaderResources(0, 16, srvs);

    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ID3D11Buffer* vb = p.Vb.Get();
    const UINT stride = 16;
    const UINT offset = 4;
    context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    context->IASetIndexBuffer(p.Ib.Get(), DXGI_FORMAT_R16_UINT, 2);
}
}


namespace
{
LONG DeviceRefCount(ID3D11Device* device) noexcept
{
    const LONG afterAdd = device->AddRef();
    device->Release();
    return afterAdd - 1;
}

Vector3 DirectionFromPixelOffset(float dxPixels, float dyPixels, const Camera& camera,
    std::uint32_t width, std::uint32_t height)
{
    const float tanHalf = std::tan(camera.VerticalFovRadians * 0.5F);
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    const float ndcX = dxPixels / (0.5F * static_cast<float>(width));
    const float ndcY = -dyPixels / (0.5F * static_cast<float>(height));
    return NormalizedVec(
        ndcX * tanHalf * aspect, ndcY * tanHalf, 1.0F);
}

double ComputeExpectedSigmaPx(double arcmin, double fovRadians, double heightPx)
{
    return arcmin * (3.14159265358979323846 / 10800.0) * heightPx
        / (2.0 * std::tan(fovRadians * 0.5));
}

double AcesCpuFormula(double x)
{
    x = x > 0.0 ? x : 0.0;
    return (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
}

double SrgbCpuFormula(double x)
{
    x = x > 0.0 ? x : 0.0;
    return (x <= 0.0031308) ? (12.92 * x) : (1.055 * std::pow(x, 1.0 / 2.4) - 0.055);
}

double ApplyMatrixCpuFormula(double x, ToneMapping tm, OutputTransform output)
{
    double v = (tm == ToneMapping::ACES) ? AcesCpuFormula(x) : x;
    return (output == OutputTransform::Srgb) ? SrgbCpuFormula(v) : v;
}

struct BenchmarkRealHarness
{
    ID3D11Device* Device = nullptr;
    ID3D11DeviceContext* Context = nullptr;
    D3D11Renderer* Renderer = nullptr;
    RenderTarget Target{};
    ComPtr<ID3D11Query> EventQuery;
};

Result<None> BenchPrepareReal(void* ctxPtr, const BenchmarkScenario& scenario)
{
    auto* h = static_cast<BenchmarkRealHarness*>(ctxPtr);
    if (scenario.CatalogSnapshot == nullptr) return Result<None>::Failure(Error{ErrorCode::InvalidInput, "null catalog"});
    const auto setCat = h->Renderer->SetCatalog(*scenario.CatalogSnapshot);
    if (setCat.HasError()) return setCat;
    return h->Renderer->ResizeTarget(scenario.Width, scenario.Height);
}

Result<None> BenchRenderReal(void* ctxPtr, const BenchmarkScenario& scenario)
{
    auto* h = static_cast<BenchmarkRealHarness*>(ctxPtr);
    return h->Renderer->Render(scenario.Camera, scenario.Settings, h->Target);
}

Result<None> BenchSyncReal(void* ctxPtr)
{
    auto* h = static_cast<BenchmarkRealHarness*>(ctxPtr);
    h->Context->End(h->EventQuery.Get());
    h->Context->Flush();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
    while (true)
    {
        const HRESULT hr = h->Context->GetData(h->EventQuery.Get(), nullptr, 0,
            static_cast<UINT>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
        if (hr == S_OK) return Result<None>::Success();
        if (hr != S_FALSE)
        {
            return Result<None>::Failure(Error{ErrorCode::RenderInitializationFailed, "real benchmark event query failed"});
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return Result<None>::Failure(Error{ErrorCode::RenderInitializationFailed, "real benchmark event query timeout"});
        }
        std::this_thread::yield();
    }
}

void RunBenchmarkIntegrationChecks(ID3D11Device* device, ID3D11DeviceContext* context)
{
    SystemClock systemClock;
    IClock& clockInterface = systemClock;
    const MonotonicTimestamp t0 = clockInterface.Now();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    const MonotonicTimestamp t1 = clockInterface.Now();
    Check(t1.count() >= t0.count() && std::isfinite(t1.count()) && (t1 - t0).count() >= 2.0,
          "SystemClock IClock::Now monotonic non-decreasing in millisecond units");

    RenderTargetFixture rt;
    Check(CreateRenderTargetFixture(device, 256, 256, rt), "benchmark integration RT fixture created");
    auto rendererRes = D3D11Renderer::Create(device, context);
    Check(rendererRes.HasValue(), "benchmark integration D3D11Renderer created");
    if (!rendererRes.HasValue()) return;
    auto& renderer = rendererRes.Value();
    Check(renderer->ResizeTarget(256, 256).HasValue(), "benchmark integration renderer resized");

    BenchmarkRealHarness harness;
    harness.Device = device;
    harness.Context = context;
    harness.Renderer = renderer.get();
    harness.Target = RenderTarget{rt.Rtv.Get(), 256, 256};
    D3D11_QUERY_DESC qdesc{};
    qdesc.Query = D3D11_QUERY_EVENT;
    Check(SUCCEEDED(device->CreateQuery(&qdesc, harness.EventQuery.GetAddressOf())), "benchmark event query created");

    const std::vector<StarRecord> stars = {
        MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F}),
        MakeStar(2, NormalizedVec(0.1F, 0.05F, 1.0F), 2.0F, Color3{1.0F, 0.9F, 0.8F}),
        MakeStar(3, NormalizedVec(-0.08F, 0.06F, 1.0F), 3.0F, Color3{0.8F, 0.9F, 1.0F})
    };
    const Catalog cat = MakeCatalog(stars);
    const auto catPtr = std::make_shared<const Catalog>(cat);

    std::vector<BenchmarkScenario> scenarios;
    for (const BloomMode bloom : {BloomMode::Classic, BloomMode::SoftHdr})
    {
        BenchmarkScenario s;
        s.Id = bloom == BloomMode::Classic ? "real-classic" : "real-soft";
        s.Label = s.Id;
        s.CatalogKey = "integrationSmall";
        s.CatalogDisplayName = cat.Metadata().DisplayName;
        s.CatalogStarCount = cat.Size();
        s.Width = 256;
        s.Height = 256;
        s.Bloom = bloom;
        s.Settings.Bloom = bloom;
        s.Settings.SizeMode = (bloom == BloomMode::Classic) ? StarSizeMode::Legacy : StarSizeMode::Angular;
        s.SizeMode = s.Settings.SizeMode;
        s.Settings.LegacyPixelSigma = 1.0F;
        s.CpuGenerationTimeMs = 2.5;
        s.CpuGenerationTimeValid = true;
        s.WarmupFrames = 4;
        s.MeasuredFrames = 16;
        s.TargetGpuSamples = 16;
        s.CatalogSnapshot = catPtr;
        scenarios.push_back(s);
    }

    RendererStatisticsSource statsAdapter(*renderer);
    BenchmarkRunner runner(systemClock, statsAdapter);
    BenchmarkCallbacks callbacks;
    callbacks.UserContext = &harness;
    callbacks.PrepareFn = &BenchPrepareReal;
    callbacks.RenderFn = &BenchRenderReal;
    callbacks.SyncFn = &BenchSyncReal;
    BenchmarkRunOptions options;
    options.ScenarioBudgetMs = 20000.0;
    BenchmarkRunMetadata metadata;
    metadata.Mode = "smoke";
    metadata.DriverRequest = "hardware";
    metadata.Environment.DriverType = "warp";
    metadata.Environment.IsHardware = false;
    metadata.Environment.GpuDriverVersion = "test-env";

    const auto run = runner.Run(scenarios, options, callbacks, metadata);
    Check(run.HasValue() && run.Value().Complete && run.Value().Scenarios.size() == 2U,
          "real D3D11Renderer + RendererStatisticsSource + BenchmarkRunner completes both scenarios");
    if (!run.HasValue()) return;
    const auto& rep = run.Value();
    Check(!rep.ReferenceGrade, "integration smoke report ReferenceGrade=false");
    const auto& classicRes = rep.Scenarios[0];
    const auto& softRes = rep.Scenarios[1];
    Check(classicRes.Complete && classicRes.GpuTotalMs.Count == 16 && classicRes.FrameIntervalMs.Count == 16
              && classicRes.FrameIntervalMs.Valid && classicRes.FrameIntervalMs.Mean > 0.0
              && classicRes.GpuTotalMs.Valid && classicRes.GpuTotalMs.Min >= 0.0
              && classicRes.CpuSubmitMs.Count == 16 && classicRes.CpuSubmitMs.Mean >= 0.0,
          "real Classic benchmark report has 16 unique GPU samples, 16 frame intervals, and separate CPU submit stats");
    Check(classicRes.PassGpu[0].Valid && classicRes.PassGpu[5].Valid && !classicRes.PassGpu[1].Valid
              && classicRes.PassGpu[1].Stats.Count == 0,
          "real Classic pass summary marks only StarSplat and Composite active/valid");
    Check(softRes.Complete && softRes.GpuTotalMs.Count == 16 && softRes.FrameIntervalMs.Count == 16
              && softRes.PassGpu[0].Valid && softRes.PassGpu[1].Valid && softRes.PassGpu[2].Valid
              && softRes.PassGpu[3].Valid && softRes.PassGpu[5].Valid
              && !softRes.PassGpu[4].ExpectedActive && !softRes.PassGpu[4].Valid
              && softRes.PassGpu[4].Stats.Count == 0 && softRes.PassGpuSamplesMs[4].empty(),
          "real SoftHdr benchmark report has five active pass summaries valid (16 each) and folded Upscale inactive/zero");
}

void TestClassicPresentationAndBloom(ID3D11Device* device, ID3D11DeviceContext* context)
{
    RenderTargetFixture rt;
    Check(CreateRenderTargetFixture(device, 128, 128, rt), "C23 128x128 fixture created");
    if (rt.Rtv == nullptr) return;

    auto rendererRes = D3D11Renderer::Create(device, context);
    Check(rendererRes.HasValue() && rendererRes.Value() != nullptr, "C23 renderer created");
    if (!rendererRes.HasValue() || rendererRes.Value() == nullptr) return;
    std::unique_ptr<D3D11Renderer>& renderer = rendererRes.Value();
    Check(renderer->ResizeTarget(128, 128).HasValue(), "C23 ResizeTarget 128 initial");

    const Camera cam{};
    const float zeroBg[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    const float nonZeroBg[4] = {0.03F, 0.02F, 0.04F, 0.37F};
    const RenderTarget target{rt.Rtv.Get(), 128, 128};

    // Full 2x2 matrix with bright star and bloom intensity 0 to isolate tonemapping/output stages.
    RenderSettings baseS = BaseSettings();
    baseS.SizeMode = StarSizeMode::Legacy;
    baseS.LegacyPixelSigma = 2.0F;
    baseS.Exposure = 0.0F;
    baseS.BloomIntensity = 0.0F;
    baseS.Bloom = BloomMode::Classic;
    baseS.Tonemapping = ToneMapping::Off;
    baseS.Output = OutputTransform::Linear;

    const Catalog brightStar = MakeCatalog({MakeStar(200, Vector3{0.0F, 0.0F, 1.0F}, -2.0F, Color3{0.5F, 0.8F, 1.0F})});
    Check(renderer->SetCatalog(brightStar).HasValue(), "C23 set bright matrix star");

    std::vector<float> baseStarOnlyPixels;
    std::vector<float> outPixels;
    ClearTarget(context, rt, zeroBg);
    Check(renderer->Render(cam, baseS, target).HasValue(), "matrix baseline star-only Off/Linear render succeeds");
    ReadTargetPixels(context, rt, baseStarOnlyPixels);

    const std::pair<ToneMapping, OutputTransform> combos[4] = {
        {ToneMapping::Off, OutputTransform::Linear},
        {ToneMapping::ACES, OutputTransform::Linear},
        {ToneMapping::Off, OutputTransform::Srgb},
        {ToneMapping::ACES, OutputTransform::Srgb}};

    float matrixMaxErr[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    for (int idx = 0; idx < 4; ++idx)
    {
        RenderSettings s = baseS;
        s.Tonemapping = combos[idx].first;
        s.Output = combos[idx].second;
        ClearTarget(context, rt, nonZeroBg);
        Check(renderer->Render(cam, s, target).HasValue(), "matrix cell Render succeeds");
        ReadTargetPixels(context, rt, outPixels);

        double maxErr = 0.0;
        bool alphaExact = true;
        bool farBgExact = true;
        for (std::size_t i = 0; i < outPixels.size(); i += 4)
        {
            alphaExact = alphaExact && (outPixels[i + 3] == 0.37F);
            for (std::size_t ch = 0; ch < 3; ++ch)
            {
                const double expected = static_cast<double>(nonZeroBg[ch])
                    + ApplyMatrixCpuFormula(baseStarOnlyPixels[i + ch], s.Tonemapping, s.Output);
                const double err = std::fabs(static_cast<double>(outPixels[i + ch]) - expected);
                if (err > maxErr) maxErr = err;
            }
        }
        farBgExact = (outPixels[0] == nonZeroBg[0] && outPixels[1] == nonZeroBg[1] && outPixels[2] == nonZeroBg[2]);
        Check(alphaExact, "composite preserves caller alpha bit-exact across matrix cell");
        Check(farBgExact, "composite leaves unrelated caller background RGB unchanged bit-exact");
        matrixMaxErr[idx] = static_cast<float>(maxErr);
        Check(maxErr < 0.002, "matrix output pixels match independent CPU ACES/sRGB formulas within 0.002");
    }
    std::cout << "C23MatrixMaxErr OffLinear=" << matrixMaxErr[0] << " AcesLinear=" << matrixMaxErr[1]
              << " OffSrgb=" << matrixMaxErr[2] << " AcesSrgb=" << matrixMaxErr[3] << '\n';

    // Dark-value brightening in Srgb relative to Linear verifies no double gamma / independent sRGB.
    RenderSettings srgbS = baseS;
    srgbS.Output = OutputTransform::Srgb;
    ClearTarget(context, rt, zeroBg);
    renderer->Render(cam, srgbS, target);
    ReadTargetPixels(context, rt, outPixels);
    bool srgbDarkBrightened = false;
    for (std::size_t i = 0; i < baseStarOnlyPixels.size(); i += 4)
    {
        const float b = baseStarOnlyPixels[i];
        if (b > 0.001F && b < 0.05F && outPixels[i] > b)
        {
            srgbDarkBrightened = true;
            break;
        }
    }
    Check(srgbDarkBrightened, "sRGB output brightens dark linear values relative to Linear output");

    // Exposure applied once: +1 EV ratio ~2.0 (not 4.0).
    RenderSettings exp1 = baseS;
    exp1.Exposure = 1.0F;
    ClearTarget(context, rt, zeroBg);
    renderer->Render(cam, exp1, target);
    std::vector<float> expPixels;
    ReadTargetPixels(context, rt, expPixels);
    std::vector<float> baseZeroBgPixels(baseStarOnlyPixels.size());
    ClearTarget(context, rt, zeroBg);
    renderer->Render(cam, baseS, target);
    ReadTargetPixels(context, rt, baseZeroBgPixels);
    const Moments mExp0 = ComputeMoments(baseZeroBgPixels, 128, 128, zeroBg, true);
    const Moments mExp1 = ComputeMoments(expPixels, 128, 128, zeroBg, true);
    const double expRatio = (mExp1.SumR + mExp1.SumG + mExp1.SumB) / (mExp0.SumR + mExp0.SumG + mExp0.SumB);
    CheckNear(expRatio, 2.0, 0.04, "exposure +1 EV doubles linear star radiance (applied once, not squared)");
    Check(expRatio < 3.0, "exposure not applied twice (ratio far from 4)");

    // C05 UI<->linear mappings verified at UI boundary only.
    CheckNear(BloomThresholdToUi(0.08F), 8.0, 1e-5, "C05 BloomThresholdToUi maps 0.08 linear to UI 8");
    CheckNear(BloomThresholdFromUi(8.0F), 0.08, 1e-7, "C05 BloomThresholdFromUi maps UI 8 to linear 0.08");
    CheckNear(BloomThresholdFromUi(BloomThresholdToUi(0.08F)), 0.08, 1e-7, "C05 threshold UI round-trip identity");
    CheckNear(BloomIntensityFromUi(BloomIntensityToUi(0.5F)), 0.5, 1e-6, "C05 intensity sqrt(2*linear) mapping round-trip");
    CheckNear(BloomIntensityToUi(0.5F), 1.0, 1e-6, "C05 intensity UI display for linear 0.5 is sqrt(1)=1");

    // Classic bloom threshold and intensity behavior on bright star above linear threshold.
    const Catalog bloomStar = MakeCatalog({MakeStar(201, Vector3{0.0F, 0.0F, 1.0F}, -2.0F, Color3{1.0F, 1.0F, 1.0F})});
    Check(renderer->SetCatalog(bloomStar).HasValue(), "set bright star for bloom tests");
    RenderSettings bloomS = baseS;
    bloomS.BloomIntensity = 0.0F;
    bloomS.BloomThreshold = 0.08F;

    auto renderSum = [&](const RenderSettings& s, std::vector<float>& outVec) -> double
    {
        ClearTarget(context, rt, zeroBg);
        renderer->Render(cam, s, target);
        ReadTargetPixels(context, rt, outVec);
        double sum = 0.0;
        for (float v : outVec) sum += v;
        return sum;
    };

    std::vector<float> imgB0, imgB1, imgBHalf;
    const double sumB0 = renderSum(bloomS, imgB0);
    bloomS.BloomIntensity = 1.0F;
    const double sumB1 = renderSum(bloomS, imgB1);
    bloomS.BloomIntensity = 0.5F;
    const double sumBHalf = renderSum(bloomS, imgBHalf);

    // Sum of bloom light alone = sum(render with intensity) - sum(render with intensity 0).
    const double bloomDiff1 = sumB1 - sumB0;
    const double bloomDiffHalf = sumBHalf - sumB0;
    Check(bloomDiff1 > 0.05, "classic bloom intensity > 0 adds positive bloom energy");
    CheckNear(bloomDiffHalf / bloomDiff1, 0.5, 0.03, "bloom intensity 0.5 vs 1.0 scales bloom energy linearly");

    // Verify bloom halo extends spatially away from direct star center (difference pixels beyond 4 px).
    double farHaloDiffSum = 0.0;
    for (std::uint32_t y = 0; y < 128; ++y)
    {
        for (std::uint32_t x = 0; x < 128; ++x)
        {
            const double dx = static_cast<double>(x) + 0.5 - 64.0;
            const double dy = static_cast<double>(y) + 0.5 - 64.0;
            const double dist = std::sqrt(dx * dx + dy * dy);
            if (dist > 4.0 && dist < 9.0)
            {
                const std::size_t idx = (static_cast<std::size_t>(y) * 128 + x) * 4;
                for (int ch = 0; ch < 3; ++ch)
                {
                    const double d = static_cast<double>(imgB1[idx + ch]) - imgB0[idx + ch];
                    if (d > 0.0) farHaloDiffSum += d;
                }
            }
        }
    }
    Check(farHaloDiffSum > 0.01, "bloom produces halo energy beyond 4px from star center");

    // Linear threshold used unscaled: threshold 0.0 admits far more taps than linear 0.08 (not 0.0008 after UI divide).
    bloomS.BloomIntensity = 0.5F;
    bloomS.BloomThreshold = 0.0F;
    const double sumThresh0 = renderSum(bloomS, outPixels);
    bloomS.BloomThreshold = 0.08F;
    const double sumThresh008 = renderSum(bloomS, outPixels);
    const double bloomAt0 = sumThresh0 - sumB0;
    const double bloomAt008 = sumThresh008 - sumB0;
    Check(bloomAt0 > bloomAt008, "lower linear bloom threshold yields more bloom than 0.08");
    Check(bloomAt008 < 0.85 * bloomAt0, "bloom threshold 0.08 used as linear value (not divided by 100 UI scaling)");

    // Extinction / dimming manual factors: 1/(1+strength), combined multiplicatively, uniform across screen.
    const Catalog extStar = MakeCatalog({MakeStar(202, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})});
    Check(renderer->SetCatalog(extStar).HasValue(), "set star for extinction/dimming tests");
    RenderSettings extS = baseS;
    extS.BloomIntensity = 0.0F;
    auto integratedStarSum = [&]() -> double
    {
        ClearTarget(context, rt, zeroBg);
        renderer->Render(cam, extS, target);
        std::vector<float> tmp;
        ReadTargetPixels(context, rt, tmp);
        const Moments m = ComputeMoments(tmp, 128, 128, zeroBg, true);
        return m.SumR + m.SumG + m.SumB;
    };
    const double sOff = integratedStarSum();
    extS.ExtinctionPreview = 1.0F;
    const double sExt1 = integratedStarSum();
    extS.ExtinctionPreview = 0.0F;
    extS.DimmingPreview = 1.0F;
    const double sDim1 = integratedStarSum();
    extS.DimmingPreview = 2.0F;
    const double sDim2 = integratedStarSum();
    extS.ExtinctionPreview = 1.0F;
    const double sBoth = integratedStarSum();
    CheckNear(sExt1 / sOff, 0.5, 0.01, "ExtinctionPreview=1 attenuates by 1/(1+1)=0.5");
    CheckNear(sDim1 / sOff, 0.5, 0.01, "DimmingPreview=1 attenuates by 1/(1+1)=0.5");
    CheckNear(sDim2 / sOff, 1.0 / 3.0, 0.01, "DimmingPreview=2 attenuates by 1/(1+2)=1/3");
    CheckNear(sBoth / sOff, 1.0 / 6.0, 0.01, "combined Ext=1 Dim=2 attenuates multiplicatively to 1/6");

    // Screen-position independence: same attenuation ratio for star offset by integer pixels (+24, +16).
    extS.ExtinctionPreview = 0.0F;
    extS.DimmingPreview = 0.0F;
    const Vector3 offDir = DirectionFromPixelOffset(24.0F, 16.0F, cam, 128, 128);
    const Catalog offExtStar = MakeCatalog({MakeStar(203, offDir, 0.0F, Color3{1.0F, 1.0F, 1.0F})});
    auto renderSumRgb = [&]() -> double
    {
        ClearTarget(context, rt, zeroBg);
        renderer->Render(cam, extS, target);
        std::vector<float> tmp;
        ReadTargetPixels(context, rt, tmp);
        double s = 0.0;
        for (std::size_t i = 0; i < tmp.size(); i += 4) s += tmp[i] + tmp[i + 1] + tmp[i + 2];
        return s;
    };
    Check(renderer->SetCatalog(offExtStar).HasValue(), "set offset star for uniformity check");
    const double offSBase = renderSumRgb();
    extS.ExtinctionPreview = 1.0F;
    const double offSAtten = renderSumRgb();
    const double centerRatio = sExt1 / sOff;
    const double offRatio = offSAtten / offSBase;
    CheckNear(offRatio, 0.5, 0.01, "offset star attenuated by same 0.5 factor");
    CheckNear(offRatio, centerRatio, 0.01, "attenuation factor is uniform (no screen-center approximation)");

    // Resize behavior: new dims allocated on ResizeTarget, centroid moves to new center, old size rejected.
    {
        Check(renderer->SetCatalog(MakeCatalog({MakeStar(204, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})})).HasValue(), "resize set star");
        RenderSettings pureS = baseS;
        ClearTarget(context, rt, zeroBg);
        renderer->Render(cam, pureS, {rt.Rtv.Get(), 128, 128});
        std::vector<float> beforeOtherRtPixels;
        ReadTargetPixels(context, rt, beforeOtherRtPixels);

        RenderTargetFixture rtNew;
        Check(CreateRenderTargetFixture(device, 256, 192, rtNew), "256x192 resize target fixture");
        Check(renderer->ResizeTarget(256, 192).HasValue(), "ResizeTarget to 256x192 succeeds");
        ClearTarget(context, rtNew, zeroBg);
        Check(renderer->Render(cam, pureS, {rtNew.Rtv.Get(), 256, 192}).HasValue(), "Render into 256x192 target succeeds");
        std::vector<float> newPixels;
        Check(ReadTargetPixels(context, rtNew, newPixels), "256x192 readback succeeds");
        const Moments mNew = ComputeMoments(newPixels, 256, 192, zeroBg, true);
        CheckNear(mNew.MeanX, 128.0, 0.15, "resized star centroid X at new 256 center");
        CheckNear(mNew.MeanY, 96.0, 0.15, "resized star centroid Y at new 192 center");

        std::vector<float> afterOtherRtPixels;
        ReadTargetPixels(context, rt, afterOtherRtPixels);
        Check(beforeOtherRtPixels == afterOtherRtPixels, "rendering into resized RT does not touch other target pixels");

        auto oldSizeRender = renderer->Render(cam, pureS, {rt.Rtv.Get(), 128, 128});
        Check(oldSizeRender.HasError() && oldSizeRender.Error().Code == ErrorCode::InvalidInput
            && oldSizeRender.Error().Field.has_value() && *oldSizeRender.Error().Field == "target",
            "Render to old mismatched dims after resize rejected InvalidInput field=target");

        const LONG refBeforeSameResize = DeviceRefCount(device);
        for (int i = 0; i < 5; ++i) renderer->ResizeTarget(256, 192);
        context->Flush();
        Check(DeviceRefCount(device) == refBeforeSameResize, "same-size ResizeTarget calls do not recreate GPU resources");

        // C24 enables SoftHdr branch: SoftHdr render succeeds on resized geometry.
        RenderSettings softHdr = pureS;
        softHdr.Bloom = BloomMode::SoftHdr;
        ClearTarget(context, rtNew, zeroBg);
        auto softRes = renderer->Render(cam, softHdr, {rtNew.Rtv.Get(), 256, 192});
        Check(softRes.HasValue(), "SoftHdr render succeeds on resized target (C24)");
    }

    // Steady-state zero allocation with ACES + Srgb + positive bloom intensity active.
    Check(renderer->ResizeTarget(128, 128).HasValue(), "resize back to 128 for allocation test");
    RenderSettings heavyS = BaseSettings();
    heavyS.Tonemapping = ToneMapping::ACES;
    heavyS.Output = OutputTransform::Srgb;
    heavyS.Bloom = BloomMode::Classic;
    heavyS.BloomIntensity = 0.5F;
    heavyS.BloomThreshold = 0.08F;
    Check(renderer->SetCatalog(brightStar).HasValue(), "allocation test set bright catalog");
    for (int i = 0; i < 10; ++i) renderer->Render(cam, heavyS, target);
    context->Flush();
    TAllocationCount = 0;
    TCountAllocations = true;
    for (int i = 0; i < 100; ++i) renderer->Render(cam, heavyS, target);
    TCountAllocations = false;
    Check(TAllocationCount == 0, "zero thread_local C++ heap allocations over 100 ACES+Srgb+ClassicBloom Render calls");
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->Flush();
}

std::uint64_t Fnv1a64OfFloats(const std::vector<float>& values)
{
    std::uint64_t hash = 14695981039346656037ull;
    const auto* bytes = reinterpret_cast<const unsigned char*>(values.data());
    const std::size_t count = values.size() * sizeof(float);
    for (std::size_t i = 0; i < count; ++i)
    {
        hash ^= static_cast<std::uint64_t>(bytes[i]);
        hash *= 1099511628211ull;
    }
    return hash;
}

double TotalRgbSum(const std::vector<float>& pixels)
{
    double sum = 0.0;
    for (std::size_t i = 0; i < pixels.size(); i += 4)
    {
        sum += pixels[i] + pixels[i + 1] + pixels[i + 2];
    }
    return sum;
}

void TestSoftHdrPipeline(ID3D11Device* device, ID3D11DeviceContext* context)
{
    RenderTargetFixture rt;
    Check(CreateRenderTargetFixture(device, 192, 192, rt), "C24 192x192 fixture created");
    if (rt.Rtv == nullptr) return;

    auto rendererRes = D3D11Renderer::Create(device, context);
    Check(rendererRes.HasValue() && rendererRes.Value() != nullptr, "C24 renderer created");
    if (!rendererRes.HasValue() || rendererRes.Value() == nullptr) return;
    std::unique_ptr<D3D11Renderer>& renderer = rendererRes.Value();
    Check(renderer->ResizeTarget(192, 192).HasValue(), "C24 ResizeTarget 192 initial");

    const Camera cam{};
    const RenderTarget target{rt.Rtv.Get(), 192, 192};
    const float zeroBg[4] = {0.0F, 0.0F, 0.0F, 0.0F};

    RenderSettings baseS = BaseSettings();
    baseS.SizeMode = StarSizeMode::Legacy;
    baseS.LegacyPixelSigma = 2.0F;
    baseS.Exposure = 0.0F;
    baseS.Bloom = BloomMode::SoftHdr;
    baseS.BloomIntensity = 0.0F;
    baseS.BloomThreshold = 0.08F;
    baseS.Tonemapping = ToneMapping::Off;
    baseS.Output = OutputTransform::Linear;

    const Catalog brightCat = MakeCatalog({MakeStar(300, Vector3{0.0F, 0.0F, 1.0F}, -2.0F, Color3{1.0F, 1.0F, 1.0F})});
    Check(renderer->SetCatalog(brightCat).HasValue(), "C24 set bright star catalog");

    auto renderInto = [&](const RenderSettings& s, std::vector<float>& outPixels) -> bool
    {
        ClearTarget(context, rt, zeroBg);
        const bool ok = renderer->Render(cam, s, target).HasValue();
        return ok && ReadTargetPixels(context, rt, outPixels);
    };

    // Intensity=0 Soft output matches Classic star-only linear output (no extra bloom/gain factor).
    std::vector<float> softI0, classicI0;
    RenderSettings classicZero = baseS;
    classicZero.Bloom = BloomMode::Classic;
    Check(renderInto(baseS, softI0), "Soft BloomIntensity=0 render succeeds");
    Check(renderInto(classicZero, classicI0), "Classic BloomIntensity=0 render succeeds");
    float zeroIntensityMaxDiff = 0.0F;
    for (std::size_t i = 0; i < softI0.size(); i += 4)
    {
        for (int ch = 0; ch < 3; ++ch)
        {
            const float d = std::fabs(softI0[i + ch] - classicI0[i + ch]);
            if (d > zeroIntensityMaxDiff) zeroIntensityMaxDiff = d;
        }
    }
    std::cout << "C24SoftIntensityZeroMaxDiff=" << zeroIntensityMaxDiff << '\n';
    Check(zeroIntensityMaxDiff < 0.002F, "Soft HDR BloomIntensity=0 matches pure star HDR (zero bloom contribution)");

    // Intensity > 0 adds bloom energy and outer halo beyond direct star footprint; monotonic intensity.
    RenderSettings s05 = baseS;
    s05.BloomIntensity = 0.5F;
    RenderSettings s10 = baseS;
    s10.BloomIntensity = 1.0F;
    std::vector<float> softI05, softI10;
    Check(renderInto(s05, softI05), "Soft intensity 0.5 render succeeds");
    Check(renderInto(s10, softI10), "Soft intensity 1.0 render succeeds");
    const double sumI0 = TotalRgbSum(softI0);
    const double bloomAddedHalf = TotalRgbSum(softI05) - sumI0;
    const double bloomAddedOne = TotalRgbSum(softI10) - sumI0;
    Check(bloomAddedOne > 0.05, "Soft HDR positive intensity adds bloom energy");
    Check(bloomAddedHalf > 0.0 && bloomAddedHalf < bloomAddedOne, "Soft HDR bloom energy increases monotonically with intensity (source spread coupling noted)");

    double outerHaloSum = 0.0;
    for (std::uint32_t y = 0; y < 192; ++y)
    {
        for (std::uint32_t x = 0; x < 192; ++x)
        {
            const double dx = static_cast<double>(x) + 0.5 - 96.0;
            const double dy = static_cast<double>(y) + 0.5 - 96.0;
            const double r = std::sqrt(dx * dx + dy * dy);
            if (r > 10.0 && r < 24.0)
            {
                const std::size_t idx = (static_cast<std::size_t>(y) * 192 + x) * 4;
                for (int ch = 0; ch < 3; ++ch)
                {
                    const double d = static_cast<double>(softI10[idx + ch]) - softI0[idx + ch];
                    if (d > 0.0) outerHaloSum += d;
                }
            }
        }
    }
    std::cout << "C24SoftBloomEnergy half=" << bloomAddedHalf << " one=" << bloomAddedOne
              << " outerRing10to24Diff=" << outerHaloSum << '\n';
    Check(outerHaloSum > 0.01, "Soft HDR bloom halo reaches outer ring r=10..24px");

    // Threshold monotonicity at fixed intensity (spread fixed by intensity): linear threshold direct use.
    RenderSettings th0 = s05;
    th0.BloomThreshold = 0.0F;
    std::vector<float> imgTh0, imgTh008;
    Check(renderInto(th0, imgTh0) && renderInto(s05, imgTh008), "Soft threshold comparison renders succeed");
    const double bloomAtTh0 = TotalRgbSum(imgTh0) - sumI0;
    const double bloomAtTh008 = TotalRgbSum(imgTh008) - sumI0;
    std::cout << "C24SoftThreshold bloomSumAt0=" << bloomAtTh0 << " bloomSumAt008=" << bloomAtTh008
              << " ratio008to0=" << (bloomAtTh008 / (bloomAtTh0 > 0.0 ? bloomAtTh0 : 1.0)) << '\n';
    Check(bloomAtTh0 > bloomAtTh008 && bloomAtTh008 > 0.0, "lower linear Soft threshold produces more bloom than 0.08");
    Check(bloomAtTh008 < 0.98 * bloomAtTh0, "Soft threshold 0.08 used directly as linear (not UI/100)");

    // Soft HDR 2x2 matrix with positive bloom intensity (verify CPU ACES/sRGB formulas from Off/Linear output).
    RenderSettings linPos = s05;
    std::vector<float> softLinPixels;
    Check(renderInto(linPos, softLinPixels), "Soft Off/Linear baseline with bloom render succeeds");
    const std::pair<ToneMapping, OutputTransform> softCombos[4] = {
        {ToneMapping::Off, OutputTransform::Linear},
        {ToneMapping::ACES, OutputTransform::Linear},
        {ToneMapping::Off, OutputTransform::Srgb},
        {ToneMapping::ACES, OutputTransform::Srgb}};
    float softMatrixErr[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    for (int idx = 0; idx < 4; ++idx)
    {
        RenderSettings s = linPos;
        s.Tonemapping = softCombos[idx].first;
        s.Output = softCombos[idx].second;
        std::vector<float> outPx;
        Check(renderInto(s, outPx), "Soft matrix cell render succeeds");
        double maxErr = 0.0;
        bool alphaExact = true;
        for (std::size_t i = 0; i < outPx.size(); i += 4)
        {
            alphaExact = alphaExact && std::isfinite(outPx[i]) && outPx[i] >= 0.0F;
            for (int ch = 0; ch < 3; ++ch)
            {
                const double expected = ApplyMatrixCpuFormula(softLinPixels[i + ch], s.Tonemapping, s.Output);
                const double err = std::fabs(static_cast<double>(outPx[i + ch]) - expected);
                if (err > maxErr) maxErr = err;
            }
        }
        softMatrixErr[idx] = static_cast<float>(maxErr);
        Check(alphaExact && maxErr < 0.002, "Soft matrix output matches independent CPU ACES/sRGB formulas on linear radiance");
    }
    std::cout << "C24SoftMatrixMaxErr OffLinear=" << softMatrixErr[0] << " AcesLinear=" << softMatrixErr[1]
              << " OffSrgb=" << softMatrixErr[2] << " AcesSrgb=" << softMatrixErr[3] << '\n';

    // Caller background and alpha preservation on Soft HDR with non-zero background.
    {
        const float nzBg[4] = {0.03F, 0.02F, 0.04F, 0.37F};
        ClearTarget(context, rt, nzBg);
        Check(renderer->Render(cam, s05, target).HasValue(), "Soft render on non-zero background succeeds");
        std::vector<float> nzPixels;
        ReadTargetPixels(context, rt, nzPixels);
        bool alphaOk = true;
        for (std::size_t i = 0; i < nzPixels.size(); i += 4) alphaOk = alphaOk && (nzPixels[i + 3] == 0.37F);
        const bool farBgExact = (nzPixels[0] == nzBg[0] && nzPixels[1] == nzBg[1] && nzPixels[2] == nzBg[2]);
        Check(alphaOk, "Soft HDR preserves caller alpha bit-exact");
        Check(farBgExact, "Soft HDR preserves far caller background RGB bit-exact (no clear, additive bloom)");
    }

    // Exposure once and manual preview factors on Soft pure star path.
    RenderSettings expS = baseS;
    expS.Exposure = 1.0F;
    std::vector<float> exp1Px;
    Check(renderInto(expS, exp1Px), "Soft Exposure +1 render succeeds");
    CheckNear(TotalRgbSum(exp1Px) / sumI0, 2.0, 0.05, "Soft HDR exposure applied once (+1 EV ~ 2x total linear flux)");
    Check(TotalRgbSum(exp1Px) / sumI0 < 3.0, "Soft HDR exposure not squared");

    RenderSettings extS = baseS;
    auto sumForExt = [&](const RenderSettings& s) -> double
    {
        std::vector<float> tmp;
        renderInto(s, tmp);
        return TotalRgbSum(tmp);
    };
    const double sBase = sumForExt(extS);
    extS.ExtinctionPreview = 1.0F;
    const double sExt = sumForExt(extS);
    extS.ExtinctionPreview = 0.0F;
    extS.DimmingPreview = 2.0F;
    const double sDim = sumForExt(extS);
    extS.ExtinctionPreview = 1.0F;
    const double sBoth = sumForExt(extS);
    CheckNear(sExt / sBase, 0.5, 0.01, "Soft ExtinctionPreview=1 gives 0.5 factor");
    CheckNear(sDim / sBase, 1.0 / 3.0, 0.01, "Soft DimmingPreview=2 gives 1/3 factor");
    CheckNear(sBoth / sBase, 1.0 / 6.0, 0.01, "Soft combined Ext=1 Dim=2 gives 1/6 multiplicative factor");

    // Explicit Classic vs Soft branch produces distinct outputs; Classic -> Soft -> Classic restores Classic bits.
    RenderSettings branchClassic = BaseSettings();
    branchClassic.Bloom = BloomMode::Classic;
    branchClassic.BloomIntensity = 0.5F;
    branchClassic.BloomThreshold = 0.08F;
    branchClassic.LegacyPixelSigma = 2.0F;
    branchClassic.Exposure = 0.0F;
    branchClassic.Tonemapping = ToneMapping::Off;
    branchClassic.Output = OutputTransform::Linear;
    RenderSettings branchSoft = branchClassic;
    branchSoft.Bloom = BloomMode::SoftHdr;

    std::vector<float> c1, softImg, c2;
    Check(renderInto(branchClassic, c1), "branch Classic 1 render succeeds");
    Check(renderInto(branchSoft, softImg), "branch Soft render succeeds");
    Check(renderInto(branchClassic, c2), "branch Classic 2 render succeeds");
    float branchMaxDiff = 0.0F;
    for (std::size_t i = 0; i < c1.size(); ++i)
    {
        if (i % 4 == 3) continue;
        const float d = std::fabs(c1[i] - softImg[i]);
        if (d > branchMaxDiff) branchMaxDiff = d;
    }
    std::cout << "C24BranchMaxDiff ClassicVsSoft=" << branchMaxDiff << '\n';
    Check(branchMaxDiff > 0.005F, "Classic and SoftHdr branches produce measurably different bloom outputs");
    Check(c1 == c2, "Classic output bit-identical before and after switching to SoftHdr");

    // Deterministic golden FNV-1a hashes: repeat renders and second renderer instance agree.
    std::vector<float> hashRunA, hashRunB;
    RenderSettings hashS = branchSoft;
    Check(renderInto(hashS, hashRunA) && renderInto(hashS, hashRunB), "hash repeat renders succeed");
    const std::uint64_t hA = Fnv1a64OfFloats(hashRunA);
    const std::uint64_t hB = Fnv1a64OfFloats(hashRunB);
    Check(hA == hB, "repeated Soft HDR renders have identical FNV-1a hashes");
    RenderSettings hashMatrixS = hashS;
    hashMatrixS.Tonemapping = ToneMapping::ACES;
    hashMatrixS.Output = OutputTransform::Srgb;
    std::vector<float> hashMatrixPx;
    Check(renderInto(hashMatrixS, hashMatrixPx), "hash ACES/Srgb render succeeds");
    const std::uint64_t hMatrix = Fnv1a64OfFloats(hashMatrixPx);

    auto secondRendererRes = D3D11Renderer::Create(device, context);
    Check(secondRendererRes.HasValue(), "second renderer for instance determinism created");
    if (secondRendererRes.HasValue())
    {
        auto secondR = std::move(secondRendererRes).Value();
        secondR->ResizeTarget(192, 192);
        secondR->SetCatalog(brightCat);
        ClearTarget(context, rt, zeroBg);
        Check(secondR->Render(cam, hashS, target).HasValue(), "second renderer Soft render succeeds");
        std::vector<float> secondPixels;
        ReadTargetPixels(context, rt, secondPixels);
        Check(Fnv1a64OfFloats(secondPixels) == hA, "fresh renderer instance produces identical Soft HDR golden hash");
    }
    std::cout << "C24GoldenHashes softOffLinear=0x" << std::hex << hA
              << " softAcesSrgb=0x" << hMatrix << std::dec << '\n';

    // SoftHdr before SetCatalog on fresh renderer is valid empty sky preserving background.
    auto emptyR = D3D11Renderer::Create(device, context);
    if (emptyR.HasValue())
    {
        auto er = std::move(emptyR).Value();
        er->ResizeTarget(192, 192);
        ClearTarget(context, rt, zeroBg);
        Check(er->Render(cam, hashS, target).HasValue(), "SoftHdr Render before SetCatalog succeeds as empty sky");
        std::vector<float> emptyPx;
        ReadTargetPixels(context, rt, emptyPx);
        Check(TotalRgbSum(emptyPx) == 0.0, "SoftHdr zero-star render leaves black background unchanged");
    }

    // State poison/restore on SoftHdr success and SoftHdr early errors.
    {
        PoisonResources poison;
        Check(BuildPoisonResources(device, poison), "SoftHdr state test poison resources built");
        ApplyPoisonState(context, poison);
        StateSnapshot sb;
        sb.Capture(context);
        Check(renderer->Render(cam, branchSoft, target).HasValue(), "SoftHdr render with poisoned state succeeds");
        StateSnapshot sa;
        sa.Capture(context);
        Check(StatesMatch(sb, sa), "SoftHdr success restores full caller state including t1 SRV");

        for (int mode = 0; mode < 3; ++mode)
        {
            ApplyPoisonState(context, poison);
            StateSnapshot b0;
            b0.Capture(context);
            Camera badCam = cam;
            RenderTarget badT = target;
            RenderSettings badS = branchSoft;
            if (mode == 0) badCam.VerticalFovRadians = 0.0F;
            if (mode == 1) badT.Height = 100;
            if (mode == 2) badS.BloomThreshold = 1.0F;
            auto res = renderer->Render(badCam, badS, badT);
            StateSnapshot a0;
            a0.Capture(context);
            Check(res.HasError() && StatesMatch(b0, a0), "SoftHdr early error restores full poisoned caller state");
        }
    }

    // Resize/reuse at odd and tiny dimensions with SoftHdr; strong-commit failure on oversized width.
    {
        RenderTargetFixture rtOdd, rtOne;
        Check(CreateRenderTargetFixture(device, 255, 191, rtOdd) && CreateRenderTargetFixture(device, 1, 1, rtOne),
            "odd and 1x1 target fixtures created");
        RenderSettings oddS = branchSoft;
        for (const RenderTargetFixture* fx : {&rtOdd, &rtOne})
        {
            Check(renderer->ResizeTarget(fx->Width, fx->Height).HasValue(), "ResizeTarget odd/tiny dims succeeds");
            const float clearC[4] = {0.0F, 0.0F, 0.0F, 0.4F};
            context->ClearRenderTargetView(fx->Rtv.Get(), clearC);
            Check(renderer->Render(cam, oddS, {fx->Rtv.Get(), fx->Width, fx->Height}).HasValue(),
                "SoftHdr render succeeds on odd/tiny dimensions");
            std::vector<float> tmp(static_cast<std::size_t>(fx->Width) * fx->Height * 4, -1.0F);
            context->CopyResource(fx->Staging.Get(), fx->Texture.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const bool mapOk = SUCCEEDED(context->Map(fx->Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped));
            bool finiteOk = mapOk;
            if (mapOk)
            {
                const std::size_t rb = static_cast<std::size_t>(fx->Width) * 4 * sizeof(float);
                for (std::uint32_t y = 0; y < fx->Height; ++y)
                {
                    const auto* src = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
                    auto* dst = reinterpret_cast<std::uint8_t*>(tmp.data()) + y * rb;
                    std::memcpy(dst, src, rb);
                }
                context->Unmap(fx->Staging.Get(), 0);
            }
            for (std::size_t i = 0; i < tmp.size(); i += 4) finiteOk = finiteOk && std::isfinite(tmp[i]) && tmp[i + 3] == 0.4F;
            Check(finiteOk, "odd/tiny SoftHdr readback finite with caller alpha preserved");
        }

        Check(renderer->ResizeTarget(192, 192).HasValue(), "restore ResizeTarget 192");
        ClearTarget(context, rt, zeroBg);
        Check(renderer->Render(cam, branchSoft, target).HasValue(), "baseline Soft render before failed resize");
        std::vector<float> baselineSoftPixels;
        ReadTargetPixels(context, rt, baselineSoftPixels);

        context->Flush();
        const LONG refBeforeFailResize = DeviceRefCount(device);
        auto badResize = renderer->ResizeTarget((std::numeric_limits<std::uint32_t>::max)(), 100);
        context->Flush();
        const bool badResizeCodeOk = badResize.HasError()
            && badResize.Error().Code == ErrorCode::RenderInitializationFailed
            && badResize.Error().PlatformCode.has_value()
            && FAILED(static_cast<HRESULT>(*badResize.Error().PlatformCode));
        Check(badResizeCodeOk, "oversized ResizeTarget(UINT32_MAX,100) fails with RenderInitializationFailed and failed HRESULT PlatformCode");
        Check(DeviceRefCount(device) == refBeforeFailResize, "failed ResizeTarget leaves device COM refcount unchanged");

        ClearTarget(context, rt, zeroBg);
        Check(renderer->Render(cam, branchSoft, target).HasValue(), "render to prior geometry succeeds after failed ResizeTarget");
        std::vector<float> afterFailPixels;
        ReadTargetPixels(context, rt, afterFailPixels);
        Check(baselineSoftPixels == afterFailPixels, "failed ResizeTarget preserved prior complete resource set and geometry (bit-identical pixels)");

        for (int i = 0; i < 5; ++i) renderer->ResizeTarget(192, 192);
        context->Flush();
        Check(DeviceRefCount(device) == refBeforeFailResize, "same-size ResizeTarget after SoftHdr does not recreate resources");
    }

    // Zero steady-state allocations and stable refcounts for Soft-only and alternating Classic/Soft renders.
    {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->Flush();
        for (int i = 0; i < 10; ++i) renderer->Render(cam, branchSoft, target);
        context->Flush();
        const LONG baseRefSoft = DeviceRefCount(device);
        const uint64_t seqBeforeSoft = renderer->GetStatistics().FrameSequence;
        TAllocationCount = 0;
        TCountAllocations = true;
        for (int i = 0; i < 100; ++i) renderer->Render(cam, branchSoft, target);
        TCountAllocations = false;
        context->Flush();
        Check(TAllocationCount == 0, "zero thread_local C++ allocations across 100 SoftHdr-only Render calls");
        Check(DeviceRefCount(device) == baseRefSoft, "device COM refcount unchanged over 100 SoftHdr renders");
        Check(renderer->GetStatistics().FrameSequence == seqBeforeSoft + 100, "FrameSequence advances once per Soft Render (not per pass)");

        const uint64_t seqBeforeAlt = renderer->GetStatistics().FrameSequence;
        TAllocationCount = 0;
        TCountAllocations = true;
        for (int i = 0; i < 100; ++i)
        {
            renderer->Render(cam, (i % 2 == 0) ? branchClassic : branchSoft, target);
        }
        TCountAllocations = false;
        context->Flush();
        Check(TAllocationCount == 0, "zero thread_local C++ allocations over 100 alternating Classic/SoftHdr renders");
        Check(DeviceRefCount(device) == baseRefSoft, "device COM refcount unchanged over alternating branch renders");
        Check(renderer->GetStatistics().FrameSequence == seqBeforeAlt + 100, "FrameSequence advances by 100 over alternating renders");
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->Flush();
    }
}

void TestRealCatalogsAt1080p(ID3D11Device* device, ID3D11DeviceContext* context)
{
    struct Spec
    {
        const char* FileName;
        std::size_t ExpectedStars;
    };
    const std::array<Spec, 3> specs{{
        {"RealSky.bin", 109400},
        {"hyg_v42_tycho2_250k.bin", 250000},
        {"hyg_v42_tycho2_400k.bin", 400000},
    }};

    RenderTargetFixture rtBig;
    Check(CreateRenderTargetFixture(device, 1920, 1080, rtBig), "1080p real-catalog target fixture created");
    if (rtBig.Rtv == nullptr) return;

    auto rendererRes = D3D11Renderer::Create(device, context);
    Check(rendererRes.HasValue() && rendererRes.Value() != nullptr, "renderer for real-catalog tests created");
    if (!rendererRes.HasValue() || rendererRes.Value() == nullptr) return;
    std::unique_ptr<D3D11Renderer>& renderer = rendererRes.Value();

    Check(renderer->ResizeTarget(1920, 1080).HasValue(), "ResizeTarget 1920x1080 once for all real catalogs");

    RenderSettings settings = BaseSettings();
    settings.Exposure = 3.0F;
    settings.LegacyPixelSigma = 1.0F;
    settings.Tonemapping = ToneMapping::Off;
    settings.Output = OutputTransform::Linear;
    settings.Bloom = BloomMode::Classic;
    const RenderTarget targetBig{rtBig.Rtv.Get(), 1920, 1080};
    const float blackBg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    const Camera cam{};

    PoisonResources poison;
    Check(BuildPoisonResources(device, poison), "poison resources for 1080p real-catalog state tests");

    WindowsFileSystem fileSystem;
    StrcCatalogRepository repository(fileSystem);
    std::vector<float> pixelsA;
    std::vector<float> pixelsB;
    std::uint64_t expectedSeq = 0;

    for (const Spec& spec : specs)
    {
        const std::filesystem::path path = std::filesystem::path(THESTARS_SOURCE_DIR) / "assets/catalogs" / spec.FileName;
        auto loaded = repository.Load(path);
        Check(loaded.HasValue(), "real catalog loaded via StrcCatalogRepository (never skipped)");
        if (!loaded.HasValue())
        {
            std::cerr << "Load error for " << path.string() << ": " << loaded.Error().Message << '\n';
            continue;
        }
        const Catalog& catalog = loaded.Value();

        std::size_t heroFlags = 0;
        for (const StarRecord& star : catalog.Stars())
        {
            if (star.IsHero()) ++heroFlags;
        }
        Check(catalog.Size() == spec.ExpectedStars, "real catalog exact star count matches expected");
        Check(catalog.Metadata().HeroCount == 492 && heroFlags == 492, "real catalog hero count is 492");
        Check(catalog.Metadata().Origin == CatalogOrigin::Hyg
            && catalog.Metadata().Origin != CatalogOrigin::Procedural, "real catalog non-procedural origin");
        Check(catalog.Metadata().ReadOnly, "real catalog read-only flag set");
        Check(CatalogValidator::Validate(catalog).IsValid(), "real catalog passes independent C04 validation");

        Check(renderer->SetCatalog(catalog).HasValue(), "SetCatalog real catalog at 1080p succeeds");

        ClearTarget(context, rtBig, blackBg);
        ApplyPoisonState(context, poison);
        StateSnapshot beforeState;
        beforeState.Capture(context);

        const auto t0 = std::chrono::steady_clock::now();
        auto r1 = renderer->Render(cam, settings, targetBig);
        const auto t1 = std::chrono::steady_clock::now();
        const double renderSubmitMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        Check(r1.HasValue(), "Render real catalog at 1080p succeeds");

        expectedSeq += 1;
        StateSnapshot afterState;
        afterState.Capture(context);
        Check(StatesMatch(beforeState, afterState), "real catalog Render restores poisoned caller state");

        const RenderStatistics stats = renderer->GetStatistics();
        Check(stats.CatalogStarCount == spec.ExpectedStars && stats.VisibleStarCount > 0
            && stats.VisibleStarCount <= spec.ExpectedStars && stats.CountsValid
            && stats.FrameSequence == expectedSeq, "real catalog statistics counts and frame sequence valid");
        if (stats.FrameSequence == 1U)
        {
            Check(!stats.FrameTimeValid && stats.FrameTimeMs == 0.0 && !stats.HasGpuTimings()
                      && stats.GpuTimingsFrameSequence == 0,
                  "first-ever renderer Render leaves first-frame/deferred timing validity false");
        }
        else
        {
            Check(stats.FrameTimeValid && std::isfinite(stats.FrameTimeMs) && stats.FrameTimeMs > 0.0
                      && stats.FramesPerSecond > 0.0 && std::isfinite(stats.FramesPerSecond)
                      && stats.HasGpuTimings() == stats.GpuTotalTimeValid,
                  "consecutive real catalog Render populates positive finite frame time/FPS and consistent GPU validity");
        }

        Check(ReadTargetPixels(context, rtBig, pixelsA), "real catalog 1080p readback A succeeds");
        std::uint64_t nonBg = 0;
        for (std::size_t i = 0; i < pixelsA.size(); i += 4)
        {
            if (static_cast<double>(pixelsA[i]) + pixelsA[i + 1] + pixelsA[i + 2] > 1e-4)
            {
                ++nonBg;
            }
        }
        Check(nonBg > 0, "real catalog 1080p non-background linear pixels > 0");

        ClearTarget(context, rtBig, blackBg);
        Check(renderer->Render(cam, settings, targetBig).HasValue(), "second real catalog render succeeds");
        expectedSeq += 1;
        Check(ReadTargetPixels(context, rtBig, pixelsB), "real catalog 1080p readback B succeeds");
        Check(pixelsA == pixelsB && renderer->GetStatistics().FrameSequence == expectedSeq,
            "real catalog repeated render output bit-identical and sequence advances");

        std::cout.setf(std::ios::fixed);
        std::cout.precision(3);
        std::cout << "RealCatalogTest name=" << spec.FileName
                  << " width=1920 height=1080"
                  << " stars=" << catalog.Size()
                  << " heroes=" << catalog.Metadata().HeroCount
                  << " visibleStars=" << stats.VisibleStarCount
                  << " nonBackgroundPixels=" << nonBg
                  << " renderSubmitMs=" << renderSubmitMs
                  << " frameSequence=" << stats.FrameSequence
                  << " stateRestored=1 deterministic=1\n";
    }

    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->Flush();
}
}

void TestSoftZeroBloomFastPath(ID3D11Device* device, ID3D11DeviceContext* context)
{
    auto rr = D3D11Renderer::Create(device, context);
    Check(rr.HasValue(), "E7 zero-bloom renderer created");
    if (!rr.HasValue()) return;
    auto& renderer = rr.Value();
    Check(renderer->ResizeTarget(256, 256).HasValue(), "E7 resize 256x256");
    RenderTargetFixture rt;
    Check(CreateRenderTargetFixture(device, 256, 256, rt), "E7 256x256 target fixture");
    const RenderTarget target{rt.Rtv.Get(), 256, 256};
    const float bg[4] = {0.0F, 0.0F, 0.0F, 0.0F};

    RenderSettings s0{};
    s0.Exposure = 0.0F;
    s0.LegacyPixelSigma = 2.0F;
    s0.Bloom = BloomMode::SoftHdr;
    s0.BloomIntensity = 0.0F;
    s0.Tonemapping = ToneMapping::Off;
    s0.Output = OutputTransform::Linear;
    RenderSettings classic0 = s0;
    classic0.Bloom = BloomMode::Classic;
    RenderSettings s05 = s0;
    s05.BloomIntensity = 0.5F;

    const Vector3 d2 = NormalizedVec(0.15F, 0.05F, 0.987F);
    const Catalog cat = MakeCatalog({
        MakeStar(10, Vector3{0.0F, 0.0F, 1.0F}, -2.0F, Color3{1.0F, 0.95F, 0.9F}),
        MakeStar(11, d2, 0.5F, Color3{0.8F, 0.9F, 1.0F})});
    Check(renderer->SetCatalog(cat).HasValue(), "E7 catalog set");

    auto renderInto = [&](const RenderSettings& s, std::vector<float>& out) -> bool
    {
        ClearTarget(context, rt, bg);
        return renderer->Render(Camera{}, s, target).HasValue() && ReadTargetPixels(context, rt, out);
    };

    auto maxDiffRgb = [](const std::vector<float>& a, const std::vector<float>& b) -> double
    {
        double m = 0.0;
        for (std::size_t i = 0; i < a.size(); i += 4)
            for (int c = 0; c < 3; ++c)
            {
                const double d = static_cast<double>(std::fabs(a[i + c] - b[i + c]));
                if (d > m) m = d;
            }
        return m;
    };

    std::vector<float> freshI0, classicI0;
    Check(renderInto(s0, freshI0), "E7 fresh zero-Soft render (bloom targets never written)");
    Check(renderInto(classic0, classicI0), "E7 Classic star-only render");
    const double freshVsClassicDiff = maxDiffRgb(freshI0, classicI0);
    std::cout << "E7FreshZeroSoftVsClassicMaxDiff=" << freshVsClassicDiff << '\n';
    Check(freshVsClassicDiff < 0.002, "E7 fresh zero-Soft matches Classic star-only contract");

    std::vector<float> bloomWarmA, bloomWarmB, afterBloomI0, steadyI0;
    Check(renderInto(s05, bloomWarmA) && renderInto(s05, bloomWarmB), "E7 nonzero bloom warmup renders");
    Check(renderInto(s0, afterBloomI0), "E7 zero-Soft immediately after nonzero bloom");
    Check(renderInto(s0, steadyI0), "E7 second zero-Soft steady render");
    Check(!afterBloomI0.empty() && afterBloomI0 == freshI0 && afterBloomI0 == steadyI0,
          "E7 zero-Soft after nonzero bloom bit-identical to fresh and steady zero-Soft (no stale bloom leak)");

    RenderSettings prev0 = s0;
    prev0.Tonemapping = ToneMapping::ACES;
    prev0.Output = OutputTransform::Srgb;
    prev0.ExtinctionPreview = 0.4F;
    prev0.DimmingPreview = 0.3F;
    RenderSettings prev05 = prev0;
    prev05.BloomIntensity = 0.5F;
    RenderSettings prevClassic = prev0;
    prevClassic.Bloom = BloomMode::Classic;
    std::vector<float> prevClassicPx, prevAfter, prevSteady, prevWarm;
    Check(renderInto(prevClassic, prevClassicPx), "E7 ACES/sRGB/preview Classic reference");
    Check(renderInto(prev05, prevWarm), "E7 ACES/sRGB/preview nonzero bloom");
    Check(renderInto(prev0, prevAfter), "E7 ACES/sRGB/preview zero-Soft after bloom");
    Check(renderInto(prev0, prevSteady), "E7 ACES/sRGB/preview zero-Soft steady");
    Check(prevAfter == prevSteady, "E7 preview/ACES/sRGB zero-Soft bit-identical after bloom vs steady");
    const double prevClassicDiff = maxDiffRgb(prevAfter, prevClassicPx);
    std::cout << "E7PreviewZeroSoftVsClassicMaxDiff=" << prevClassicDiff << '\n';
    Check(prevClassicDiff < 0.002, "E7 preview/ACES/sRGB zero-Soft matches Classic star-only output transforms");

    StateSnapshot stBefore, stAfter;
    stBefore.Capture(context);
    Check(renderInto(s0, steadyI0), "E7 state check zero-Soft render");
    stAfter.Capture(context);
    Check(StatesMatch(stBefore, stAfter), "E7 zero-Soft fast path restores full caller D3D11 state");
}

void TestVisibleCountRefreshPolicy(ID3D11Device* device, ID3D11DeviceContext* context)
{
    const float bg[4] = {0.1F, 0.05F, 0.02F, 0.25F};
    auto rr = D3D11Renderer::Create(device, context);
    Check(rr.HasValue(), "E6 policy renderer Create succeeds");
    if (!rr.HasValue()) return;
    auto& renderer = rr.Value();

    RenderTargetFixture rtLocal;
    Check(CreateRenderTargetFixture(device, 128, 128, rtLocal), "E6 policy 128x128 RT fixture created");
    const RenderTarget targetLocal{rtLocal.Rtv.Get(), 128, 128};
    const RenderSettings settings = BaseSettings();

    const Camera camForward{};
    Camera camSide{};
    camSide.Right = Vector3{0.0F, 0.0F, -1.0F};
    camSide.Up = Vector3{0.0F, 1.0F, 0.0F};
    camSide.Forward = Vector3{1.0F, 0.0F, 0.0F};
    Camera camBack{};
    camBack.Right = Vector3{-1.0F, 0.0F, 0.0F};
    camBack.Up = Vector3{0.0F, 1.0F, 0.0F};
    camBack.Forward = Vector3{0.0F, 0.0F, -1.0F};

    const StarRecord star1 = MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F});
    const StarRecord star2 = MakeStar(2, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F});
    const Catalog catOne = MakeCatalog({star1});
    const Catalog catTwo = MakeCatalog({star1, star2});
    const std::string fieldName = "minimumVisibleCountRefreshIntervalMs";

    Check(renderer->GetMinimumVisibleCountRefreshInterval() == 0.0, "E6 default refresh interval is 0 ms");
    Check(renderer->GetStatistics() == RenderStatistics{} && !renderer->GetStatistics().VisibleCountValid,
          "E6 initial VisibleCountValid false and default statistics");

    const double badIntervals[] = {
        -1.0, -0.0001,
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()};
    for (const double bad : badIntervals)
    {
        const auto r = renderer->SetMinimumVisibleCountRefreshInterval(bad);
        Check(r.HasError() && r.Error().Code == ErrorCode::InvalidInput
                  && r.Error().Field.has_value() && *r.Error().Field == fieldName,
              "E6 invalid interval returns InvalidInput with field");
        Check(renderer->GetMinimumVisibleCountRefreshInterval() == 0.0,
              "E6 invalid interval leaves policy at 0 unchanged");
    }

    Check(renderer->ResizeTarget(128, 128).HasValue() && renderer->SetCatalog(catTwo).HasValue(),
          "E6 resize and SetCatalog catTwo succeed");
    Check(!renderer->GetStatistics().VisibleCountValid, "E6 SetCatalog marks VisibleCountValid false until Render");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue(), "E6 default Render camForward");
    {
        const RenderStatistics st = renderer->GetStatistics();
        Check(st.CountsValid && st.VisibleCountValid && st.VisibleStarCount == 2 && st.CatalogStarCount == 2,
              "E6 default interval 0 gives fresh valid count 2");
    }
    Check(renderer->Render(camSide, settings, targetLocal).HasValue(), "E6 default Render camSide");
    Check(renderer->GetStatistics().VisibleStarCount == 0 && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().CountsValid,
          "E6 default interval 0 updates visible count every camera change");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleStarCount == 2
              && renderer->GetStatistics().VisibleCountValid,
          "E6 default interval 0 camForward count back to 2");

    Check(renderer->SetMinimumVisibleCountRefreshInterval(200.0).HasValue()
              && renderer->GetMinimumVisibleCountRefreshInterval() == 200.0,
          "E6 set 200 ms policy succeeds");
    for (const double bad : badIntervals)
    {
        Check(renderer->SetMinimumVisibleCountRefreshInterval(bad).HasError()
                  && renderer->GetMinimumVisibleCountRefreshInterval() == 200.0,
              "E6 invalid interval leaves active 200 ms policy unchanged");
    }

    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 0,
          "E6 policy activation forces fresh valid count on next Render");

    Check(renderer->SetCatalog(catOne).HasValue(), "E6 discrete SetCatalog catOne");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleStarCount == 1
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().CountsValid,
          "E6 discrete catalog change within interval produces fresh valid count 1");

    Check(renderer->Render(camSide, settings, targetLocal).HasValue(), "E6 camera-only within interval");
    {
        const RenderStatistics st = renderer->GetStatistics();
        Check(st.CountsValid && !st.VisibleCountValid && st.VisibleStarCount == 1 && st.CatalogStarCount == 1,
              "E6 camera-only within interval reuses cached count with VisibleCountValid=false and CountsValid=true");
    }
    Check(renderer->Render(camBack, settings, targetLocal).HasValue()
              && !renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 1,
          "E6 repeated camera-only changes within interval stay stale");

    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 1,
          "E6 camera returning to last counted camera within interval is exact and valid");

    RenderSettings settingsExposure = settings;
    settingsExposure.Exposure = settings.Exposure + 1.0F;
    Check(renderer->Render(camSide, settingsExposure, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 0,
          "E6 discrete RenderSettings change within interval forces fresh count for current camera");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleStarCount == 1
              && renderer->GetStatistics().VisibleCountValid,
          "E6 settings restore renders fresh count");

    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && !renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 1,
          "E6 camera-only stale state before target change");
    Check(renderer->ResizeTarget(128, 128).HasValue(), "E6 discrete ResizeTarget same size marks dirty");
    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 0,
          "E6 discrete target change within interval produces fresh valid count 0");

    Check(renderer->SetMinimumVisibleCountRefreshInterval(25.0).HasValue(), "E6 set 25 ms interval");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 1,
          "E6 25 ms first render fresh count 1");
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 0,
          "E6 camera change after interval recomputes fresh count 0");
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 1,
          "E6 next camera change after interval recomputes fresh count 1");

    Check(renderer->SetMinimumVisibleCountRefreshInterval(200.0).HasValue(), "E6 set 200 ms for reset test");
    Check(renderer->SetCatalog(catTwo).HasValue(), "E6 reset test set catTwo");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleStarCount == 2,
          "E6 reset test baseline count 2");
    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && !renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 2,
          "E6 reset test stale count 2 before ResetStatistics");
    renderer->ResetStatistics();
    Check(renderer->GetStatistics() == RenderStatistics{} && !renderer->GetStatistics().VisibleCountValid,
          "E6 ResetStatistics clears statistics including VisibleCountValid");
    Check(renderer->Render(camSide, settings, targetLocal).HasValue(), "E6 post-reset Render");
    {
        const RenderStatistics st = renderer->GetStatistics();
        Check(st.FrameSequence == 1 && st.CountsValid && st.VisibleCountValid && st.VisibleStarCount == 0,
              "E6 Render immediately after ResetStatistics forces fresh count 0 despite interval");
    }

    Check(renderer->SetCatalog(catOne).HasValue(), "E6 policy-reset test SetCatalog catOne");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleStarCount == 1,
          "E6 policy-reset baseline count 1");
    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && !renderer->GetStatistics().VisibleCountValid,
          "E6 policy-reset stale before setting interval back to 0");
    Check(renderer->SetMinimumVisibleCountRefreshInterval(0.0).HasValue()
              && renderer->GetMinimumVisibleCountRefreshInterval() == 0.0,
          "E6 reset interval back to 0 succeeds");
    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == 0,
          "E6 setting interval back to 0 refreshes stale count on next Render without further camera change");

    Check(renderer->SetMinimumVisibleCountRefreshInterval(600000.0).HasValue(), "E6 large interval set");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue(), "E6 alloc warmup first render");
    for (int w = 0; w < 30; ++w)
    {
        Camera moving{};
        const float a = 0.001F * static_cast<float>(w);
        moving.Forward = Vector3{std::sin(a), 0.0F, std::cos(a)};
        moving.Right = Vector3{std::cos(a), 0.0F, -std::sin(a)};
        moving.Up = Vector3{0.0F, 1.0F, 0.0F};
        (void)renderer->Render(moving, settings, targetLocal);
    }
    std::size_t allocCount = 0;
    int staleFrames = 0;
    TAllocationCount = 0;
    TCountAllocations = true;
    for (int i = 0; i < 200; ++i)
    {
        Camera moving{};
        const float a = 0.05F + 0.0005F * static_cast<float>(i);
        moving.Forward = Vector3{std::sin(a), 0.0F, std::cos(a)};
        moving.Right = Vector3{std::cos(a), 0.0F, -std::sin(a)};
        moving.Up = Vector3{0.0F, 1.0F, 0.0F};
        const bool ok = renderer->Render(moving, settings, targetLocal).HasValue();
        const RenderStatistics st = renderer->GetStatistics();
        if (!ok || !st.CountsValid || st.VisibleCountValid) ++allocCount;
        else ++staleFrames;
    }
    allocCount += TAllocationCount;
    TCountAllocations = false;
    Check(allocCount == 0 && staleFrames == 200,
          "E6 zero heap allocations and stale reuse across 200 moving-camera Render/GetStatistics calls");

    Check(renderer->SetMinimumVisibleCountRefreshInterval(0.0).HasValue(), "E6 export check default interval 0");
    Check(renderer->SetCatalog(catTwo).HasValue() && renderer->Render(camForward, settings, targetLocal).HasValue(),
          "E6 export baseline render");
    const RenderStatistics statsBeforeExp0 = renderer->GetStatistics();
    const auto faceDefault = renderer->RenderCubemapFace(CubemapFace::PositiveX, 256, settings);
    Check(faceDefault.HasValue(), "E6 cubemap face render succeeds under default interval");
    Check(renderer->GetStatistics() == statsBeforeExp0,
          "E6 RenderCubemapFace leaves GetStatistics bit-identical under default policy");

    Check(renderer->SetMinimumVisibleCountRefreshInterval(2000.0).HasValue(), "E6 set 2000 ms policy for export suppression test");
    Check(renderer->Render(camForward, settings, targetLocal).HasValue()
              && renderer->GetStatistics().VisibleCountValid,
          "E6 2000 ms policy fresh camForward count");
    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && !renderer->GetStatistics().VisibleCountValid,
          "E6 2000 ms policy camera-only render stale before export");
    const RenderStatistics statsBeforeExpStale = renderer->GetStatistics();
    const auto faceRateLimited = renderer->RenderCubemapFace(CubemapFace::PositiveX, 256, settings);
    Check(faceRateLimited.HasValue(), "E6 cubemap face render succeeds under 2000 ms policy");
    Check(renderer->GetStatistics() == statsBeforeExpStale,
          "E6 RenderCubemapFace preserves stale GetStatistics and interval timer state exactly");
    Check(faceDefault.HasValue() && faceRateLimited.HasValue()
              && faceDefault.Value().Width == faceRateLimited.Value().Width
              && faceDefault.Value().Pixels == faceRateLimited.Value().Pixels,
          "E6 cubemap face output pixels bit-identical between default 0 and rate-limited policies");
    Check(renderer->Render(camSide, settings, targetLocal).HasValue()
              && !renderer->GetStatistics().VisibleCountValid
              && renderer->GetStatistics().VisibleStarCount == statsBeforeExpStale.VisibleStarCount,
          "E6 post-export camera render remains stale within original interval (export did not refresh count/timer)");

    ClearTarget(context, rtLocal, bg);
    Check(renderer->Render(camSide, settings, targetLocal).HasValue(), "E6 render under stale rate-limit for pixels");
    std::vector<float> rateLimitedPixels;
    Check(ReadTargetPixels(context, rtLocal, rateLimitedPixels), "E6 readback rate-limited pixels");
    Check(renderer->SetMinimumVisibleCountRefreshInterval(0.0).HasValue(), "E6 restore 0 interval for pixel check");
    ClearTarget(context, rtLocal, bg);
    Check(renderer->Render(camSide, settings, targetLocal).HasValue(), "E6 render under default policy for pixels");
    std::vector<float> defaultPixels;
    Check(ReadTargetPixels(context, rtLocal, defaultPixels), "E6 readback default pixels");
    Check(rateLimitedPixels == defaultPixels && !rateLimitedPixels.empty(),
          "E6 rendered viewport pixels bit-identical between stale rate-limit and default policy");

    StateSnapshot beforeState;
    beforeState.Capture(context);
    Check(renderer->Render(camForward, settings, targetLocal).HasValue(), "E6 state check Render");
    StateSnapshot afterState;
    afterState.Capture(context);
    Check(StatesMatch(beforeState, afterState), "E6 D3D11 caller state restored identically");
}

static_assert(!std::is_copy_constructible_v<D3D11RenderStateScope>);
static_assert(!std::is_move_constructible_v<D3D11RenderStateScope>);

int main()
{
    const float bg[4] = {0.1F, 0.05F, 0.02F, 0.25F};

    // CPU CoordinateTransform checks.
    CheckNear(RotateDirection(Vector3{0.0F, 0.0F, 1.0F}, EulerDegrees{90.0F, 0.0F, 0.0F}).Y, -1.0, 1e-5, "X90 maps +Z to -Y");
    CheckNear(RotateDirection(Vector3{0.0F, 1.0F, 0.0F}, EulerDegrees{90.0F, 0.0F, 0.0F}).Z, 1.0, 1e-5, "X90 maps +Y to +Z");
    CheckNear(RotateDirection(Vector3{0.0F, 0.0F, 1.0F}, EulerDegrees{0.0F, 90.0F, 0.0F}).X, 1.0, 1e-5, "Y90 maps +Z to +X");
    CheckNear(RotateDirection(Vector3{1.0F, 0.0F, 0.0F}, EulerDegrees{0.0F, 0.0F, 90.0F}).Y, 1.0, 1e-5, "Z90 maps +X to +Y");
    const Vector3 baseDir = Vector3{0.2F, 0.3F, 0.9327379F};
    Check(RotateDirection(baseDir, EulerDegrees{}) == baseDir, "zero rotation identity");
    const Vector3 xyzOrder = RotateDirection(Vector3{0.0F, 1.0F, 0.0F}, EulerDegrees{90.0F, 90.0F, 0.0F});
    Check(NearVec(xyzOrder, Vector3{1.0F, 0.0F, 0.0F}, 1e-5F), "rotation order applies X then Y then Z");
    const Vector3 rotLen = RotateDirection(NormalizedVec(0.3F, 0.4F, 0.8660254F), EulerDegrees{290.0F, 0.0F, 23.33F});
    CheckNear(rotLen.Length(), 1.0, 1e-5, "catalog rotation preserves unit length");

    // CPU StarProjection checks.
    const Camera defaultCam{};
    RenderSettings projSettings = BaseSettings();
    projSettings.LegacyPixelSigma = 2.0F;
    const auto projCenter = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, defaultCam, projSettings, 100, 100);
    Check(projCenter.IsVisible, "ProjectStar forward star visible");
    CheckNear(projCenter.CenterXPixels, 50.0, 1e-4, "ProjectStar forward center X");
    CheckNear(projCenter.CenterYPixels, 50.0, 1e-4, "ProjectStar forward center Y");
    CheckNear(projCenter.SigmaPixels, 2.0, 1e-6, "ProjectStar legacy sigma passthrough");
    const auto projUp = ProjectStar(NormalizedVec(0.0F, 0.5F, 1.0F), defaultCam, projSettings, 100, 100);
    Check(projUp.IsVisible && projUp.CenterYPixels < 50.0F, "ProjectStar +Up maps to top-left smaller Y");
    Check(ProjectStar(Vector3{0.0F, 0.0F, -1.0F}, defaultCam, projSettings, 100, 100).IsVisible == false, "behind camera invisible");
    Check(!ProjectStar(Vector3{0.0F, 0.0F, 0.0005F}, defaultCam, projSettings, 100, 100).IsVisible, "near-limit viewZ<=0.001 invisible");
    Check(!ProjectStar(Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 1.0F}, defaultCam, projSettings, 100, 100).IsVisible, "NaN direction invisible in ProjectStar");
    Camera zeroFovCam = defaultCam;
    zeroFovCam.VerticalFovRadians = 0.0F;
    Check(!ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, zeroFovCam, projSettings, 100, 100).IsVisible, "zero FOV invisible in ProjectStar");
    Check(!ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, defaultCam, projSettings, 0, 100).IsVisible, "zero width invisible in ProjectStar");
    RenderSettings angularProj = BaseSettings();
    angularProj.SizeMode = StarSizeMode::Angular;
    angularProj.AngularSigma = 20.0F;
    const auto projTangent = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, defaultCam, angularProj, 512, 512);
    const double expectedFormula512 = ComputeExpectedSigmaPx(20.0, defaultCam.VerticalFovRadians, 512.0);
    CheckNear(projTangent.SigmaPixels, expectedFormula512, 1e-5, "ProjectStar uses tangent-exact angular formula");
    Camera tinyFovCam = defaultCam;
    tinyFovCam.VerticalFovRadians = 0.01F;
    CheckNear(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, tinyFovCam, angularProj, 512, 512).SigmaPixels, 100.0, 1e-6, "ProjectStar clamps sigma max to 100px");
    CheckNear(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, defaultCam, angularProj, 32, 32).SigmaPixels, 0.5, 1e-6, "ProjectStar clamps sigma min to 0.5px");

    // WARP device and renderer setup.
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    const HRESULT hrDev = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 1,
        D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf());
    Check(SUCCEEDED(hrDev) && device != nullptr && context != nullptr, "WARP FL11 device/context created");
    if (device == nullptr || context == nullptr)
    {
        return 1;
    }

    RenderTargetFixture rt;
    Check(CreateRenderTargetFixture(device.Get(), 128, 128, rt), "128x128 float render target fixture created");
    const RenderTarget target{rt.Rtv.Get(), 128, 128};
    RenderSettings settings = BaseSettings();
    settings.LegacyPixelSigma = 2.0F;

    auto rendererRes = D3D11Renderer::Create(device.Get(), context.Get());
    Check(rendererRes.HasValue() && rendererRes.Value() != nullptr, "D3D11Renderer::Create succeeds on WARP");
    if (!rendererRes.HasValue() || rendererRes.Value() == nullptr)
    {
        return 1;
    }
    std::unique_ptr<D3D11Renderer>& renderer = rendererRes.Value();

    Check(renderer->GetStatistics().FrameSequence == 0 && !renderer->GetStatistics().CountsValid
        && !renderer->GetStatistics().HasGpuTimings(), "initial statistics default invalid timing state");

    {
        auto rNoResize = renderer->Render(defaultCam, settings, target);
        Check(rNoResize.HasError() && rNoResize.Error().Code == ErrorCode::InvalidInput
            && rNoResize.Error().Field.has_value() && *rNoResize.Error().Field == "target",
            "Render before ResizeTarget fails InvalidInput field=target");
        auto rz0 = renderer->ResizeTarget(0, 128);
        Check(rz0.HasError() && rz0.Error().Code == ErrorCode::InvalidInput
            && rz0.Error().Field.has_value() && *rz0.Error().Field == "width", "ResizeTarget zero width field=width");
        auto rz1 = renderer->ResizeTarget(128, 0);
        Check(rz1.HasError() && rz1.Error().Code == ErrorCode::InvalidInput
            && rz1.Error().Field.has_value() && *rz1.Error().Field == "height", "ResizeTarget zero height field=height");
        Check(renderer->ResizeTarget(128, 128).HasValue(), "ResizeTarget 128x128 succeeds");
    }

    std::vector<float> pixels;
    std::vector<float> pixels2;

    // Render before SetCatalog is a valid zero-star empty sky.
    ClearTarget(context.Get(), rt, bg);
    Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render before SetCatalog succeeds as empty sky");
    Check(ReadTargetPixels(context.Get(), rt, pixels), "empty sky readback succeeds");
    bool emptyAllBg = true;
    for (std::size_t i = 0; i < pixels.size(); i += 4)
    {
        emptyAllBg = emptyAllBg && pixels[i] == bg[0] && pixels[i + 1] == bg[1]
            && pixels[i + 2] == bg[2] && pixels[i + 3] == bg[3];
    }
    Check(emptyAllBg, "empty sky leaves seeded background RGB and alpha bit-exact");
    Check(renderer->GetStatistics().CatalogStarCount == 0 && renderer->GetStatistics().VisibleStarCount == 0
        && renderer->GetStatistics().CountsValid, "empty sky statistics counts zero and valid");

    // Single centered star: position, PSF normalization, alpha and background preservation.
    const Catalog singleCenter = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})});
    Check(renderer->SetCatalog(singleCenter).HasValue(), "SetCatalog single centered star succeeds");
    ClearTarget(context.Get(), rt, bg);
    Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render single centered star succeeds");
    Check(ReadTargetPixels(context.Get(), rt, pixels), "centered star readback succeeds");
    const Moments mSingle = ComputeMoments(pixels, 128, 128, bg, true);
    CheckNear(mSingle.MeanX, 64.0, 0.05, "centered star centroid X ~ 64.0 (center coords)");
    CheckNear(mSingle.MeanY, 64.0, 0.05, "centered star centroid Y ~ 64.0");
    CheckNear(std::sqrt(mSingle.VarianceX), 2.0, 0.1, "legacy sigma=2 measured RMS radius X ~ 2.0");
    CheckNear(std::sqrt(mSingle.VarianceY), 2.0, 0.1, "legacy sigma=2 measured RMS radius Y ~ 2.0");
    CheckNear(mSingle.SumR, 1.0, 0.01, "normalized PSF integrated flux equals mag-0 flux (1.0)");
    CheckNear(mSingle.SumG, mSingle.SumR, 0.015 * mSingle.SumR, "white color G matches R within R11G11B10 precision");
    CheckNear(mSingle.SumB, mSingle.SumR, 0.015 * mSingle.SumR, "white color B matches R within R11G11B10 precision");
    bool alphaAllPreserved = true;
    bool cornerExactBg = (pixels[0] == bg[0] && pixels[1] == bg[1] && pixels[2] == bg[2]);
    for (std::size_t i = 0; i < pixels.size(); i += 4)
    {
        alphaAllPreserved = alphaAllPreserved && pixels[i + 3] == 0.25F;
    }
    Check(alphaAllPreserved, "destination alpha bit-preserved everywhere under ONE/ONE + alpha=0");
    Check(cornerExactBg, "unrelated far pixel RGB unchanged bit-exact (renderer does not clear)");

    // Off-center orientation checks: +Up toward smaller pixel Y, +X toward larger pixel X.
    {
        const Catalog upStar = MakeCatalog({MakeStar(2, NormalizedVec(0.0F, 0.5F, 1.0F), 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        Check(renderer->SetCatalog(upStar).HasValue(), "SetCatalog up star");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render up star");
        ReadTargetPixels(context.Get(), rt, pixels);
        const Moments mUp = ComputeMoments(pixels, 128, 128, bg, true);
        const auto expectedUp = ProjectStar(NormalizedVec(0.0F, 0.5F, 1.0F), defaultCam, settings, 128, 128);
        Check(mUp.MeanY < 64.0, "positive CameraUp component renders above screen center (top-left Y)");
        CheckNear(mUp.MeanX, expectedUp.CenterXPixels, 0.08, "up star GPU centroid X matches ProjectStar");
        CheckNear(mUp.MeanY, expectedUp.CenterYPixels, 0.08, "up star GPU centroid Y matches ProjectStar");

        const Catalog rightStar = MakeCatalog({MakeStar(3, NormalizedVec(0.5F, 0.0F, 1.0F), 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        Check(renderer->SetCatalog(rightStar).HasValue(), "SetCatalog right star");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render right star");
        ReadTargetPixels(context.Get(), rt, pixels);
        const Moments mRight = ComputeMoments(pixels, 128, 128, bg, true);
        Check(mRight.MeanX > 64.0, "+CameraRight star renders right of screen center");
        CheckNear(mRight.MeanX, ProjectStar(NormalizedVec(0.5F, 0.0F, 1.0F), defaultCam, settings, 128, 128).CenterXPixels,
            0.08, "right star GPU centroid X matches ProjectStar");
    }

    // Behind/off-camera culling.
    {
        const Catalog offStars = MakeCatalog({
            MakeStar(10, Vector3{0.0F, 0.0F, -1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}),
            MakeStar(11, NormalizedVec(1.0F, 0.0F, 0.05F), 0.0F, Color3{1.0F, 1.0F, 1.0F}),
            MakeStar(12, NormalizedVec(0.0F, 1.0F, 0.05F), 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        Check(renderer->SetCatalog(offStars).HasValue(), "SetCatalog behind/offscreen stars succeeds");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render culled stars succeeds");
        ReadTargetPixels(context.Get(), rt, pixels);
        bool culledAllBg = true;
        for (std::size_t i = 0; i < pixels.size(); i += 4)
        {
            culledAllBg = culledAllBg && pixels[i] == bg[0] && pixels[i + 1] == bg[1] && pixels[i + 2] == bg[2];
        }
        Check(culledAllBg, "behind/off-camera stars produce zero pixels on target");
        Check(renderer->GetStatistics().VisibleStarCount == 0 && renderer->GetStatistics().CatalogStarCount == 3,
            "culled stars VisibleStarCount=0 CatalogStarCount=3");
    }

    // Catalog rotation X -> Y -> Z order verified against rendered centroid vs wrong order.
    {
        const EulerDegrees rot{45.0F, 90.0F, 15.0F};
        const Vector3 starDir{0.0F, 0.0F, 1.0F};
        const Catalog rotCat = MakeCatalog({MakeStar(20, starDir, 0.0F, Color3{1.0F, 1.0F, 1.0F})}, rot);
        Check(renderer->SetCatalog(rotCat).HasValue(), "SetCatalog rotated star succeeds");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render rotated star succeeds");
        ReadTargetPixels(context.Get(), rt, pixels);
        const Moments mRot = ComputeMoments(pixels, 128, 128, bg, true);
        const auto expectedRot = ProjectStar(RotateDirection(starDir, rot), defaultCam, settings, 128, 128);
        const Vector3 wrongOrderDir = RotateDirection(RotateDirection(starDir, EulerDegrees{0.0F, rot.Y, 0.0F}), EulerDegrees{rot.X, 0.0F, rot.Z});
        const auto wrongOrderProj = ProjectStar(wrongOrderDir, defaultCam, settings, 128, 128);
        CheckNear(mRot.MeanX, expectedRot.CenterXPixels, 0.08, "rotated star centroid X matches X->Y->Z order");
        CheckNear(mRot.MeanY, expectedRot.CenterYPixels, 0.08, "rotated star centroid Y matches X->Y->Z order");
        const double wrongDist = std::hypot(mRot.MeanX - wrongOrderProj.CenterXPixels,
            mRot.MeanY - wrongOrderProj.CenterYPixels);
        Check(!wrongOrderProj.IsVisible || wrongDist > 5.0, "measured centroid not at wrong Y-before-X projection");
    }

    // Coincident overlap, partial overlap linearity, flux conservation across sigma, exposure/mag/color/distance.
    {
        const Vector3 dir{0.0F, 0.0F, 1.0F};
        const Color3 tint{0.8F, 0.6F, 0.4F};
        const Catalog oneCat = MakeCatalog({MakeStar(30, dir, 0.0F, tint)});
        const Catalog twoCoincident = MakeCatalog({
            MakeStar(31, dir, 0.0F, tint),
            MakeStar(32, dir, 0.0F, tint)});
        Check(renderer->SetCatalog(oneCat).HasValue(), "SetCatalog one star for overlap baseline");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render one star baseline");
        ReadTargetPixels(context.Get(), rt, pixels);
        const Moments mOne = ComputeMoments(pixels, 128, 128, bg, true);

        Check(renderer->SetCatalog(twoCoincident).HasValue(), "SetCatalog two coincident stars");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render two coincident stars");
        ReadTargetPixels(context.Get(), rt, pixels2);
        const Moments mTwo = ComputeMoments(pixels2, 128, 128, bg, true);
        CheckNear(mTwo.SumR, 2.0 * mOne.SumR, 0.01 * (2.0 * mOne.SumR), "coincident stars preserve both contributions (2x flux)");
        CheckNear(mTwo.SumG, 2.0 * mOne.SumG, 0.01 * (2.0 * mOne.SumG), "coincident stars G contribution 2x");
        Check(renderer->GetStatistics().VisibleStarCount == 2, "both coincident stars counted visible");

        const Vector3 offDir = DirectionFromPixelOffset(4.0F, 0.0F, defaultCam, 128, 128);
        const Catalog starAOnly = MakeCatalog({MakeStar(35, dir, 0.0F, tint)});
        const Catalog starBOnly = MakeCatalog({MakeStar(34, offDir, 0.0F, tint)});
        const Catalog pairCat = MakeCatalog({
            MakeStar(33, dir, 0.0F, tint),
            MakeStar(34, offDir, 0.0F, tint)});
        std::vector<float> imgA, imgB, imgAB;
        Check(renderer->SetCatalog(starAOnly).HasValue(), "linearity set A");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "linearity render A");
        ReadTargetPixels(context.Get(), rt, imgA);
        Check(renderer->SetCatalog(starBOnly).HasValue(), "linearity set B");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "linearity render B");
        ReadTargetPixels(context.Get(), rt, imgB);
        Check(renderer->SetCatalog(pairCat).HasValue(), "linearity set A+B");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "linearity render A+B");
        ReadTargetPixels(context.Get(), rt, imgAB);

        float maxLinearityDiff = 0.0F;
        bool linearityAlphaExact = true;
        for (std::size_t i = 0; i < imgAB.size(); i += 4)
        {
            for (std::size_t ch = 0; ch < 3; ++ch)
            {
                const float diff = std::fabs(imgAB[i + ch] - (imgA[i + ch] + imgB[i + ch] - bg[ch]));
                if (diff > maxLinearityDiff) maxLinearityDiff = diff;
            }
            linearityAlphaExact = linearityAlphaExact && (imgAB[i + 3] == bg[3]);
        }
        Check(maxLinearityDiff < 0.001F, "partially overlapping stars additive linearity through R11G11B10 HDR target (max diff < 1e-3)");
        Check(linearityAlphaExact, "overlapping pair alpha preserved everywhere");
    }

    // Flux conservation across sigma, exposure, magnitude, color, distance independence, legacy RMS sigma.
    {
        settings.LegacyPixelSigma = 0.5F;
        Check(renderer->SetCatalog(singleCenter).HasValue(), "flux test set singleCenter");
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels);
        const Moments mSigma05 = ComputeMoments(pixels, 128, 128, bg, true);
        const float peakSigma05 = PeakContribution(pixels, bg);

        settings.LegacyPixelSigma = 4.0F;
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels2);
        const Moments mSigma4 = ComputeMoments(pixels2, 128, 128, bg, true);
        const float peakSigma4 = PeakContribution(pixels2, bg);
        CheckNear(mSigma05.SumR, mSigma4.SumR, 0.04 * mSigma4.SumR, "integrated flux conserved between sigma 0.5 and sigma 4.0 (within sampling alias band)");
        Check(peakSigma05 > 4.0F * peakSigma4, "peak brightness much higher at smaller legacy sigma");

        settings.LegacyPixelSigma = 1.5F;
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels);
        const Moments mS15 = ComputeMoments(pixels, 128, 128, bg, true);
        settings.LegacyPixelSigma = 3.0F;
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels2);
        const Moments mS3 = ComputeMoments(pixels2, 128, 128, bg, true);
        CheckNear(std::sqrt(mS15.VarianceX), 1.5, 0.08, "legacy sigma=1.5 RMS measurement");
        CheckNear(std::sqrt(mS3.VarianceX), 3.0, 0.15, "legacy sigma=3.0 RMS measurement");

        settings = BaseSettings();
        settings.LegacyPixelSigma = 2.0F;
        settings.Exposure = 0.0F;
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels);
        const double baseFluxSum = ComputeMoments(pixels, 128, 128, bg, true).SumR;

        settings.Exposure = 1.0F;
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels2);
        CheckNear(ComputeMoments(pixels2, 128, 128, bg, true).SumR / baseFluxSum, 2.0, 0.02, "exposure +1 EV doubles integrated flux");

        settings.Exposure = -1.0F;
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels2);
        CheckNear(ComputeMoments(pixels2, 128, 128, bg, true).SumR / baseFluxSum, 0.5, 0.01, "exposure -1 EV halves integrated flux");

        settings = BaseSettings();
        settings.LegacyPixelSigma = 2.0F;
        const Catalog mag25 = MakeCatalog({MakeStar(40, Vector3{0.0F, 0.0F, 1.0F}, 2.5F, Color3{1.0F, 1.0F, 1.0F})});
        Check(renderer->SetCatalog(mag25).HasValue(), "SetCatalog mag 2.5 star");
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels2);
        CheckNear(ComputeMoments(pixels2, 128, 128, bg, true).SumR / baseFluxSum, 0.1, 0.002, "magnitude +2.5 gives 0.1x flux (10^(-0.4*mag))");

        StarRecord farStar = MakeStar(41, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 0.5F, 0.25F});
        farStar.DistancePc = 10.0F;
        const Catalog nearDistCat = MakeCatalog({farStar});
        farStar.DistancePc = 5000.0F;
        const Catalog farDistCat = MakeCatalog({farStar});
        Check(renderer->SetCatalog(nearDistCat).HasValue(), "SetCatalog distance=10");
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels);
        Check(renderer->SetCatalog(farDistCat).HasValue(), "SetCatalog distance=5000");
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        ReadTargetPixels(context.Get(), rt, pixels2);
        Check(pixels == pixels2, "distance has no attenuation (identical pixels for 10pc vs 5000pc)");
        const Moments mTint = ComputeMoments(pixels2, 128, 128, bg, true);
        CheckNear(mTint.SumG / mTint.SumR, 0.5, 0.01, "linear RGB green ratio 0.5 preserved");
        CheckNear(mTint.SumB / mTint.SumR, 0.25, 0.01, "linear RGB blue ratio 0.25 preserved");
        settings = BaseSettings();
        settings.LegacyPixelSigma = 2.0F;
    }

    // Fresh default Legacy 0.5 px point-source sigma is FOV-independent across 60/20/1 degrees on CPU and GPU.
    {
        Check(RenderSettings{}.SizeMode == StarSizeMode::Legacy && RenderSettings{}.LegacyPixelSigma == 0.5F,
              "RenderSettings default is Legacy with 0.5 px sigma");
        RenderSettings defaultLegacy = BaseSettings();
        defaultLegacy.SizeMode = StarSizeMode::Legacy;
        defaultLegacy.LegacyPixelSigma = 0.5F;

        Check(renderer->SetCatalog(singleCenter).HasValue(), "Legacy FOV sweep set singleCenter star");
        std::vector<float> refPixels;
        const float degFovs[3] = {60.0F, 20.0F, 1.0F};
        bool allCpuSigmaHalf = true;
        bool allGpuEqual60 = true;
        bool allFinitePositive = true;
        double minRms = 10.0;
        double maxRms = 0.0;
        const double degToRad = 3.14159265358979323846 / 180.0;
        for (int i = 0; i < 3; ++i)
        {
            Camera cam = defaultCam;
            cam.VerticalFovRadians = static_cast<float>(static_cast<double>(degFovs[i]) * degToRad);
            const auto proj = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, cam, defaultLegacy, 128, 128);
            allCpuSigmaHalf = allCpuSigmaHalf && proj.IsVisible &&
                std::fabs(proj.SigmaPixels - 0.5F) < 1e-6F;

            ClearTarget(context.Get(), rt, bg);
            const bool rendered = renderer->Render(cam, defaultLegacy, target).HasValue();
            std::vector<float> pxNow;
            const bool readOk = rendered && ReadTargetPixels(context.Get(), rt, pxNow);
            allFinitePositive = allFinitePositive && readOk;
            if (readOk)
            {
                const Moments m = ComputeMoments(pxNow, 128, 128, bg, true);
                const double rms = std::sqrt(m.VarianceX);
                minRms = (rms < minRms) ? rms : minRms;
                maxRms = (rms > maxRms) ? rms : maxRms;
                allFinitePositive = allFinitePositive && std::isfinite(rms) && m.SumR > 0.0;
                if (i == 0) refPixels = pxNow;
                else allGpuEqual60 = allGpuEqual60 && (pxNow == refPixels);
            }
        }
        Check(allCpuSigmaHalf, "CPU ProjectStar default Legacy sigma is 0.5 px at 60, 20, and 1 degree FOV");
        Check(allGpuEqual60 && allFinitePositive, "WARP GPU Legacy 0.5 px render is bit-identical across 60/20/1 deg FOV with positive finite flux");
        Check(minRms >= 0.40 && maxRms <= 0.62, "WARP GPU Legacy discrete RMS stays within discrete-sampling bound of 0.5 px");
        std::cout << "legacyPointSourceSigmaSweep cpuSigma=0.5 fovDeg=60,20,1 rmsMin=" << minRms << " rmsMax=" << maxRms
                  << " gpuIdenticalAcrossFov=" << (allGpuEqual60 ? 1 : 0) << '\n';

        Camera subDegreeCam = defaultCam;
        subDegreeCam.VerticalFovRadians = static_cast<float>(0.25 * degToRad);
        Check(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, subDegreeCam, defaultLegacy, 128, 128).IsVisible &&
                  ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, subDegreeCam, defaultLegacy, 128, 128).SigmaPixels == 0.5F,
              "Core Camera projection still supports FOV below 1 degree in (0, pi)");

        Camera oneDegCam = defaultCam;
        oneDegCam.VerticalFovRadians = static_cast<float>(degToRad);
        RenderSettings angularOneDeg = defaultLegacy;
        angularOneDeg.SizeMode = StarSizeMode::Angular;
        angularOneDeg.AngularSigma = 1.0F;
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(oneDegCam, angularOneDeg, target).HasValue(), "Angular render at 1 deg FOV succeeds");
        std::vector<float> angOnePixels;
        Check(ReadTargetPixels(context.Get(), rt, angOnePixels), "Angular 1 deg readback succeeds");
        const double angRms = std::sqrt(ComputeMoments(angOnePixels, 128, 128, bg, true).VarianceX);
        Check(angOnePixels != refPixels && angRms > 1.5, "Angular sizing remains available and broadens at 1 degree FOV unlike Legacy");
        std::cout << "angularAtOneDegRmsSigma=" << angRms << '\n';

        settings = BaseSettings();
        settings.LegacyPixelSigma = 2.0F;
    }

    // Angular tangent sizing on GPU (FOV=1.2 rad separates tangent from linear by ~14%).
    {
        RenderTargetFixture rtLarge;
        Check(CreateRenderTargetFixture(device.Get(), 1280, 1280, rtLarge), "1280x1280 target fixture created");
        const RenderTarget targetLarge{rtLarge.Rtv.Get(), 1280, 1280};
        Check(renderer->ResizeTarget(1280, 1280).HasValue(), "ResizeTarget 1280");

        Camera angCam = defaultCam;
        angCam.VerticalFovRadians = 1.2F;
        RenderSettings angSettings = BaseSettings();
        angSettings.SizeMode = StarSizeMode::Angular;
        angSettings.AngularSigma = 2.0F;

        const double expectedTangent = ComputeExpectedSigmaPx(2.0, 1.2, 1280.0);
        const double linearValue = 2.0 * (3.14159265358979323846 / 10800.0) * 1280.0 / 1.2;
        Check(expectedTangent > 0.5 && expectedTangent < 100.0, "angular test expected sigma inside unclamped 0.5-100 range");
        CheckNear(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, angCam, angSettings, 1280, 1280).SigmaPixels,
            expectedTangent, 1e-5, "CPU ProjectStar sigma matches tangent-exact formula at FOV=1.2");

        Check(renderer->SetCatalog(singleCenter).HasValue(), "SetCatalog center star for angular test");
        const float zeroBg[4] = {0.0F, 0.0F, 0.0F, 0.0F};
        ClearTarget(context.Get(), rtLarge, zeroBg);
        Check(renderer->Render(angCam, angSettings, targetLarge).HasValue(), "Render angular tangent star succeeds");
        std::vector<float> largePixels;
        Check(ReadTargetPixels(context.Get(), rtLarge, largePixels), "large angular readback");
        const Moments mAng = ComputeMoments(largePixels, 1280, 1280, zeroBg, false);
        const double measuredSigma = std::sqrt(mAng.VarianceX);
        CheckNear(measuredSigma, expectedTangent, expectedTangent * 0.04, "GPU angular RMS sigma within 4% of tangent formula");
        Check(std::fabs(measuredSigma - expectedTangent) < std::fabs(measuredSigma - linearValue),
            "GPU angular sigma closer to tangent formula than linear approximation");

        angCam.VerticalFovRadians = 0.8F;
        const double expectedTangent08 = ComputeExpectedSigmaPx(2.0, 0.8, 1280.0);
        ClearTarget(context.Get(), rtLarge, zeroBg);
        Check(renderer->Render(angCam, angSettings, targetLarge).HasValue(), "Render angular at FOV 0.8");
        ReadTargetPixels(context.Get(), rtLarge, largePixels);
        CheckNear(std::sqrt(ComputeMoments(largePixels, 1280, 1280, zeroBg, false).VarianceX),
            expectedTangent08, expectedTangent08 * 0.04, "GPU angular sigma scales with FOV per tangent formula");
        Check(std::fabs(expectedTangent08 - expectedTangent) > 0.2 * expectedTangent, "angular sigma changes meaningfully with FOV");

        // Min clamp on GPU through Render with small height target.
        const float bg64[4] = {0.0F, 0.0F, 0.0F, 0.0F};
        RenderTargetFixture rt32;
        Check(CreateRenderTargetFixture(device.Get(), 32, 32, rt32), "32x32 fixture for min sigma clamp");
        Check(renderer->ResizeTarget(32, 32).HasValue(), "ResizeTarget 32");
        RenderSettings ang32 = BaseSettings();
        ang32.SizeMode = StarSizeMode::Angular;
        ang32.AngularSigma = 1.0F;
        ClearTarget(context.Get(), rt32, bg64);
        Check(renderer->Render(defaultCam, ang32, {rt32.Rtv.Get(), 32, 32}).HasValue(), "Render clamped min angular sigma succeeds");
        std::vector<float> px32;
        ReadTargetPixels(context.Get(), rt32, px32);
        Check(ComputeMoments(px32, 32, 32, bg64, false).SumR > 0.5, "clamped min angular star deposits positive flux");

        Check(renderer->ResizeTarget(128, 128).HasValue(), "restore ResizeTarget 128");
        settings = BaseSettings();
        settings.LegacyPixelSigma = 2.0F;
    }

    // SetCatalog failure preserves previous GPU catalog; empty catalog clears cleanly; re-upload works.
    {
        Check(renderer->SetCatalog(singleCenter).HasValue(), "preservation set valid baseline catalog");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "preservation baseline render");
        ReadTargetPixels(context.Get(), rt, pixels);
        const uint64_t baselineSeq = renderer->GetStatistics().FrameSequence;

        StarRecord nonUnit = MakeStar(50, Vector3{2.0F, 0.0F, 0.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F});
        StarRecord zeroTemp = MakeStar(51, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F});
        zeroTemp.TemperatureK = 0.0F;
        StarRecord nanMag = MakeStar(52, Vector3{0.0F, 0.0F, 1.0F}, std::numeric_limits<float>::quiet_NaN(), Color3{1.0F, 1.0F, 1.0F});
        const Catalog badNonUnit = MakeCatalog({nonUnit});
        const Catalog badZeroTemp = MakeCatalog({zeroTemp});
        const Catalog badNanMag = MakeCatalog({nanMag});
        const Catalog badDupIds = MakeCatalog({
            MakeStar(60, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}),
            MakeStar(60, Vector3{0.1F, 0.0F, 0.9949875F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        const Catalog badRot = MakeCatalog({MakeStar(61, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})}, EulerDegrees{400.0F, 0.0F, 0.0F});

        const Catalog* invalidCatalogs[] = {&badNonUnit, &badZeroTemp, &badNanMag, &badDupIds, &badRot};
        int preservedCount = 0;
        for (const Catalog* bad : invalidCatalogs)
        {
            auto res = renderer->SetCatalog(*bad);
            ClearTarget(context.Get(), rt, bg);
            auto renderRes = renderer->Render(defaultCam, settings, target);
            ReadTargetPixels(context.Get(), rt, pixels2);
            if (res.HasError() && res.Error().Code == ErrorCode::InvalidField && pixels == pixels2)
            {
                ++preservedCount;
            }
        }
        Check(preservedCount == 5, "5 invalid SetCatalog cases return InvalidField and preserve prior rendered catalog pixels");

        const Catalog emptyCat = MakeCatalog({});
        Check(renderer->SetCatalog(emptyCat).HasValue(), "SetCatalog empty catalog after non-empty succeeds");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "Render empty catalog succeeds");
        ReadTargetPixels(context.Get(), rt, pixels2);
        bool emptyBg = true;
        for (std::size_t i = 0; i < pixels2.size(); i += 4)
        {
            emptyBg = emptyBg && pixels2[i] == bg[0] && pixels2[i + 1] == bg[1] && pixels2[i + 2] == bg[2];
        }
        Check(emptyBg && renderer->GetStatistics().CatalogStarCount == 0 && renderer->GetStatistics().VisibleStarCount == 0,
            "empty catalog renders pure background with zero star counts");

        Check(renderer->SetCatalog(singleCenter).HasValue(), "re-upload non-empty after empty succeeds");
        Check(renderer->Render(defaultCam, settings, target).HasValue(), "render after re-upload succeeds");
        (void)baselineSeq;
    }

    // Statistics dirty-cache updates on camera change without SetCatalog.
    {
        Check(renderer->SetCatalog(singleCenter).HasValue(), "stats cache set catalog");
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
        Check(renderer->GetStatistics().VisibleStarCount == 1, "forward star visible count 1 before camera flip");
        Camera flippedCam = defaultCam;
        flippedCam.Right = Vector3{-1.0F, 0.0F, 0.0F};
        flippedCam.Up = Vector3{0.0F, 1.0F, 0.0F};
        flippedCam.Forward = Vector3{0.0F, 0.0F, -1.0F};
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(flippedCam, settings, target).HasValue(), "render flipped camera succeeds");
        Check(renderer->GetStatistics().VisibleStarCount == 0, "visible count updates to 0 on camera change without SetCatalog");
        ClearTarget(context.Get(), rt, bg);
        renderer->Render(defaultCam, settings, target);
    }

    // Ordered compaction spans partial and full 256-thread workgroups with deterministic overlapping output.
    {
        const std::array<std::uint32_t, 10> counts = {1U, 63U, 64U, 65U, 255U, 256U, 257U, 511U, 512U, 513U};
        for (const std::uint32_t count : counts)
        {
            std::vector<StarRecord> orderedStars;
            orderedStars.reserve(count);
            for (std::uint32_t i = 0; i < count; ++i)
            {
                const bool visible = i % 3U != 1U;
                orderedStars.push_back(MakeStar(i + 1U,
                    visible ? Vector3{0.0F, 0.0F, 1.0F} : Vector3{0.0F, 0.0F, -1.0F},
                    static_cast<float>(i % 7U) * 0.25F,
                    Color3{0.8F, 0.6F, 0.4F}));
            }
            const Catalog orderedCatalog = MakeCatalog(orderedStars);
            Check(renderer->SetCatalog(orderedCatalog).HasValue(), "ordered compaction workgroup-boundary SetCatalog");
            ClearTarget(context.Get(), rt, bg);
            Check(renderer->Render(defaultCam, settings, target).HasValue(), "ordered compaction boundary render A");
            ReadTargetPixels(context.Get(), rt, pixels);
            const std::uint64_t actualVisible = renderer->GetStatistics().VisibleStarCount;
            const std::uint64_t expectedVisible = count - (count + 1U) / 3U;
            if (actualVisible != expectedVisible)
            {
                std::cerr << "ordered boundary count=" << count << " actualVisible=" << actualVisible
                          << " expectedVisible=" << expectedVisible << '\n';
            }
            Check(actualVisible == expectedVisible,
                "ordered compaction boundary visible count matches alternating source pattern");
            ClearTarget(context.Get(), rt, bg);
            Check(renderer->Render(defaultCam, settings, target).HasValue(), "ordered compaction boundary render B");
            ReadTargetPixels(context.Get(), rt, pixels2);
            Check(pixels == pixels2, "ordered compaction overlapping output is bit-identical across workgroup boundary");
        }
    }

    // State poisoning and exact restoration on success and early errors.
    {
        PoisonResources poison;
        Check(BuildPoisonResources(device.Get(), poison), "poison resources built");
        const Camera cam = defaultCam;
        const RenderSettings goodSettings = settings;

        // Success path with poisoned state (including non-null VB0, IB, CB, SRVs, RTVs, DSV, viewports).
        ApplyPoisonState(context.Get(), poison);
        StateSnapshot snapSuccessBefore;
        snapSuccessBefore.Capture(context.Get());
        Check(renderer->Render(cam, goodSettings, target).HasValue(), "render with poisoned state succeeds");
        StateSnapshot snapSuccessAfter;
        snapSuccessAfter.Capture(context.Get());
        Check(StatesMatch(snapSuccessBefore, snapSuccessAfter), "full state restored after successful Render");

        struct FailureCase
        {
            const char* Label;
            ErrorCode ExpectedCode;
            const char* ExpectedField;
            int Kind;
        };
        const FailureCase cases[] = {
            {"null RTV", ErrorCode::InvalidInput, "target.Rtv", 0},
            {"mismatched dims", ErrorCode::InvalidInput, "target", 1},
            {"cross-device RTV", ErrorCode::InvalidInput, "target.Rtv", 2},
            {"non-orthonormal camera", ErrorCode::InvalidSettings, "", 3},
            {"NaN camera FOV", ErrorCode::InvalidSettings, "", 4},
            {"NaN settings exposure", ErrorCode::InvalidSettings, "", 5},
            {"invalid bloom enum rejected", ErrorCode::InvalidSettings, "render.bloomMode", 6},
            {"out-of-range bloom threshold", ErrorCode::InvalidSettings, "render.bloomThreshold", 7},
            {"FOV at pi upper bound", ErrorCode::InvalidSettings, "camera.verticalFovRadians", 8},
        };

        ComPtr<ID3D11Device> otherDev;
        ComPtr<ID3D11DeviceContext> otherCtx;
        D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 1, D3D11_SDK_VERSION,
            otherDev.GetAddressOf(), nullptr, otherCtx.GetAddressOf());
        RenderTargetFixture otherRt;
        Check(CreateRenderTargetFixture(otherDev.Get(), 128, 128, otherRt), "cross-device RTV fixture");

        int restoredErrors = 0;
        for (const FailureCase& fc : cases)
        {
            ApplyPoisonState(context.Get(), poison);
            StateSnapshot before;
            before.Capture(context.Get());
            const uint64_t seqBefore = renderer->GetStatistics().FrameSequence;

            RenderTarget t = target;
            Camera c = cam;
            RenderSettings s = goodSettings;
            switch (fc.Kind)
            {
                case 0: t.Rtv = nullptr; break;
                case 1: t.Width = 127; break;
                case 2: t.Rtv = otherRt.Rtv.Get(); break;
                case 3: c.Right = Vector3{0.5F, 0.0F, 0.0F}; break;
                case 4: c.VerticalFovRadians = std::numeric_limits<float>::quiet_NaN(); break;
                case 5: s.Exposure = std::numeric_limits<float>::quiet_NaN(); break;
                case 6: s.Bloom = static_cast<BloomMode>(99); break;
                case 7: s.BloomThreshold = 1.0F; break;
                case 8: c.VerticalFovRadians = 3.14159265F; break;
                default: break;
            }

            auto result = renderer->Render(c, s, t);
            StateSnapshot after;
            after.Capture(context.Get());
            const bool codeOk = result.HasError() && result.Error().Code == fc.ExpectedCode;
            const bool fieldOk = std::string_view(fc.ExpectedField).empty()
                || (result.HasError() && result.Error().Field.has_value() && *result.Error().Field == fc.ExpectedField);
            const bool stateOk = StatesMatch(before, after);
            const bool seqOk = renderer->GetStatistics().FrameSequence == seqBefore;
            if (codeOk && fieldOk && stateOk && seqOk)
            {
                ++restoredErrors;
            }
            else
            {
                std::cerr << "failure case " << fc.Label << " codeOk=" << codeOk
                          << " fieldOk=" << fieldOk << " stateOk=" << stateOk << " seqOk=" << seqOk << '\n';
            }
        }
        Check(restoredErrors == 9, "all 9 Render early-failure cases return expected codes/fields and restore full state without sequence increment");

        // Cross-device check on Render before ResizeTarget too.
        auto freshRes = D3D11Renderer::Create(device.Get(), context.Get());
        Check(freshRes.HasValue(), "fresh renderer for pre-ResizeTarget state test");
        ApplyPoisonState(context.Get(), poison);
        StateSnapshot preResizeBefore;
        preResizeBefore.Capture(context.Get());
        if (freshRes.HasValue())
        {
            auto rPre = freshRes.Value()->Render(cam, goodSettings, target);
            Check(rPre.HasError() && rPre.Error().Code == ErrorCode::InvalidInput
                && rPre.Error().Field.has_value() && *rPre.Error().Field == "target",
                "fresh renderer Render without ResizeTarget InvalidInput field=target");
        }
        StateSnapshot preResizeAfter;
        preResizeAfter.Capture(context.Get());
        Check(StatesMatch(preResizeBefore, preResizeAfter), "pre-ResizeTarget failure restores poisoned state");
        freshRes.Value().reset();

        // Direct D3D11RenderStateScope guard test with explicit Restore and idempotency.
        ApplyPoisonState(context.Get(), poison);
        StateSnapshot directBefore;
        directBefore.Capture(context.Get());
        LONG directRefBefore = DeviceRefCount(device.Get());
        {
            D3D11RenderStateScope guard(context.Get());
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->RSSetState(nullptr);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
            D3D11_VIEWPORT vpOne{0.0F, 0.0F, 5.0F, 6.0F, 0.0F, 1.0F};
            context->RSSetViewports(1, &vpOne);
            guard.Restore();
            guard.Restore();
        }
        LONG directRefAfter = DeviceRefCount(device.Get());
        StateSnapshot directAfter;
        directAfter.Capture(context.Get());
        Check(StatesMatch(directBefore, directAfter), "D3D11RenderStateScope explicit double Restore idempotent and exact");
        Check(directRefBefore == directRefAfter, "D3D11RenderStateScope releases captured COM refs symmetrically");

        // Reset to clean context bindings for allocation/refcount tests.
        context->OMSetRenderTargets(0, nullptr, nullptr);
        ID3D11ShaderResourceView* nullSrvs[16] = {};
        context->VSSetShaderResources(0, 16, nullSrvs);
        context->PSSetShaderResources(0, 16, nullSrvs);
        context->VSSetShader(nullptr, nullptr, 0);
        context->PSSetShader(nullptr, nullptr, 0);
        ID3D11Buffer* nullCb = nullptr;
        context->VSSetConstantBuffers(0, 1, &nullCb);
        context->PSSetConstantBuffers(0, 1, &nullCb);
        ID3D11SamplerState* nullSampler = nullptr;
        context->PSSetSamplers(0, 1, &nullSampler);
        context->IASetInputLayout(nullptr);
        ID3D11Buffer* nullBuf = nullptr;
        const UINT zeroStride = 0;
        const UINT zeroOffset = 0;
        context->IASetVertexBuffers(0, 1, &nullBuf, &zeroStride, &zeroOffset);
        context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
        context->Flush();
    }

    // Zero steady-state allocation, stable refcounts, deterministic pixels, statistics contract.
    {
        Check(renderer->SetCatalog(singleCenter).HasValue(), "steady set catalog");
        Check(renderer->ResizeTarget(128, 128).HasValue(), "steady resize target");
        settings = BaseSettings();
        settings.LegacyPixelSigma = 2.0F;
        const Camera cam = defaultCam;
        for (int i = 0; i < 10; ++i)
        {
            renderer->Render(cam, settings, target);
        }
        context->Flush();
        const LONG deviceRefBaseline = DeviceRefCount(device.Get());
        const uint64_t seqStart = renderer->GetStatistics().FrameSequence;

        TAllocationCount = 0;
        TCountAllocations = true;
        for (int i = 0; i < 200; ++i)
        {
            renderer->Render(cam, settings, target);
        }
        TCountAllocations = false;
        const std::size_t steadyAllocCount = TAllocationCount;
        const LONG deviceRefAfter = DeviceRefCount(device.Get());
        Check(steadyAllocCount == 0, "zero thread_local C++ heap allocations across 200 steady-state Render calls");
        Check(deviceRefBaseline == deviceRefAfter, "device COM refcount unchanged across 200 Render calls");
        Check(renderer->GetStatistics().FrameSequence == seqStart + 200, "FrameSequence advanced by exactly 200");

        TAllocationCount = 0;
        TCountAllocations = true;
        for (int i = 0; i < 20; ++i)
        {
            RenderSettings changedSettings = settings;
            changedSettings.Exposure = (i % 2 == 0) ? 0.5F : 1.0F;
            changedSettings.LegacyPixelSigma = (i % 2 == 0) ? 2.0F : 2.5F;
            renderer->Render(cam, changedSettings, target);
        }
        TCountAllocations = false;
        Check(TAllocationCount == 0, "zero thread_local C++ heap allocations even when settings values change per frame");
        const RenderStatistics steadyStats = renderer->GetStatistics();
        Check(steadyStats.FrameTimeValid && std::isfinite(steadyStats.FrameTimeMs)
            && steadyStats.FrameTimeMs > 0.0 && steadyStats.FramesPerSecond > 0.0
            && std::isfinite(steadyStats.FramesPerSecond),
            "C37 steady-state frame time and FPS populated from positive finite intervals");
        Check(!steadyStats.CpuGenerationTimeValid && steadyStats.CpuGenerationTimeMs == 0.0,
            "renderer keeps CPU generation fields invalid for adapter mapping");
        Check(steadyStats.HasGpuTimings() == steadyStats.GpuTotalTimeValid
            && ((steadyStats.GpuTotalTimeValid && steadyStats.GpuTimingsFrameSequence > 0U
                 && steadyStats.GpuTimingsFrameSequence <= steadyStats.FrameSequence)
                || (!steadyStats.GpuTotalTimeValid && steadyStats.GpuTimingsFrameSequence == 0U)),
            "C37 GPU timing validity and GpuTimingsFrameSequence consistent on WARP");

        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(cam, settings, target).HasValue(), "determinism render 1");
        ReadTargetPixels(context.Get(), rt, pixels);
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(cam, settings, target).HasValue(), "determinism render 2");
        ReadTargetPixels(context.Get(), rt, pixels2);
        Check(pixels == pixels2, "repeated cleared-RTV renders produce bit-identical pixel buffers");

        // SetCatalog buffer replacement does not leak COM device refs.
        for (int i = 0; i < 3; ++i)
        {
            renderer->SetCatalog(singleCenter);
            renderer->SetCatalog(MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}), MakeStar(2, NormalizedVec(0.2F, 0.1F, 1.0F), 1.0F, Color3{1.0F, 1.0F, 1.0F})}));
        }
        context->Flush();
        const LONG refAfterCatalogWarm = DeviceRefCount(device.Get());
        const Catalog smallCat = singleCenter;
        const Catalog twoStarCat = MakeCatalog({
            MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}),
            MakeStar(2, NormalizedVec(0.2F, 0.1F, 1.0F), 1.0F, Color3{1.0F, 1.0F, 1.0F})});
        int catalogRefStable = 0;
        for (int i = 0; i < 20; ++i)
        {
            renderer->SetCatalog(i % 2 == 0 ? twoStarCat : smallCat);
            context->Flush();
            if (DeviceRefCount(device.Get()) == refAfterCatalogWarm) ++catalogRefStable;
        }
        Check(catalogRefStable == 20, "20 SetCatalog buffer/SRV replacements keep device COM refcount constant");

        context->Flush();
        const LONG beforeScopedRenderer = DeviceRefCount(device.Get());
        {
            auto inner = D3D11Renderer::Create(device.Get(), context.Get());
            if (inner.HasValue())
            {
                inner.Value()->ResizeTarget(128, 128);
                inner.Value()->SetCatalog(twoStarCat);
                inner.Value()->Render(cam, settings, target);
                inner.Value().reset();
            }
        }
        context->Flush();
        Check(DeviceRefCount(device.Get()) == beforeScopedRenderer, "renderer teardown releases all internal GPU resources");
    }

    {
        RendererStatisticsSource adapter(*renderer);
        IRenderStatisticsSource& sourceInterface = adapter;
        const RenderStatistics baseSnapshot = sourceInterface.Snapshot();
        Check(baseSnapshot == renderer->GetStatistics() && !baseSnapshot.CpuGenerationTimeValid
                  && baseSnapshot.CpuGenerationTimeMs == 0.0,
              "IRenderStatisticsSource Snapshot matches D3D11Renderer GetStatistics with CPU fields invalid");
        const RenderStatistics withCpu = adapter.SnapshotWithCpuGeneration(42.5, true);
        RenderStatistics expectedCpu = baseSnapshot;
        expectedCpu.CpuGenerationTimeMs = 42.5;
        expectedCpu.CpuGenerationTimeValid = true;
        Check(withCpu == expectedCpu, "RendererStatisticsSource maps valid presenter CPU generation latency into snapshot");
        const RenderStatistics invalidCpu = adapter.SnapshotWithCpuGeneration(99.0, false);
        Check(!invalidCpu.CpuGenerationTimeValid && invalidCpu.CpuGenerationTimeMs == 0.0
                  && invalidCpu.GpuTotalTimeMs == baseSnapshot.GpuTotalTimeMs,
              "RendererStatisticsSource invalid CPU flag clears CPU value without touching GPU fields");
        Check(!MapCpuGenerationIntoStatistics(baseSnapshot, std::numeric_limits<double>::quiet_NaN(), true).CpuGenerationTimeValid
                  && !MapCpuGenerationIntoStatistics(baseSnapshot, -1.0, true).CpuGenerationTimeValid,
              "MapCpuGenerationIntoStatistics rejects NaN and negative CPU values");

        Check(renderer->IsGpuTimingEnabled(), "D3D11Renderer GPU timing enabled by default");
        renderer->SetGpuTimingEnabled(false);
        Check(!renderer->IsGpuTimingEnabled() && !renderer->GetStatistics().GpuTotalTimeValid
                  && !renderer->GetStatistics().PassGpuTimeValid[0]
                  && renderer->GetStatistics().GpuTimingsFrameSequence == 0U
                  && renderer->GetStatistics().GpuTotalTimeMs == 0.0,
              "SetGpuTimingEnabled(false) immediately clears GPU validity and values");
        renderer->SetGpuTimingEnabled(true);
        Check(renderer->IsGpuTimingEnabled(), "SetGpuTimingEnabled(true) restores preference flag");
        renderer->ResetStatistics();
        Check(renderer->GetStatistics() == RenderStatistics{}, "ResetStatistics resets GetStatistics to default value");
        Check(renderer->Render(defaultCam, settings, target).HasValue()
                  && renderer->GetStatistics().FrameSequence == 1U
                  && renderer->GetStatistics().FrameTimeValid == false,
              "Render after ResetStatistics refreshes FrameSequence=1 and first-frame invalid time");
    }

    // S1 star triangle strip: caller TRIANGLESTRIP state restored and diagonal quad matches CPU projection.
    {
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        StateSnapshot stripBefore;
        stripBefore.Capture(context.Get());
        RenderSettings stripSettings = BaseSettings();
        stripSettings.LegacyPixelSigma = 2.0F;
        Check(renderer->Render(defaultCam, stripSettings, target).HasValue(), "S1 Render succeeds with caller TRIANGLESTRIP topology");
        StateSnapshot stripAfter;
        stripAfter.Capture(context.Get());
        Check(StatesMatch(stripBefore, stripAfter), "S1 Render restores caller TRIANGLESTRIP topology and state");
        D3D11_PRIMITIVE_TOPOLOGY topoNow = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
        context->IAGetPrimitiveTopology(&topoNow);
        Check(topoNow == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, "S1 explicit caller topology after Render is TRIANGLESTRIP");
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        const Vector3 diagDir = NormalizedVec(0.3F, -0.2F, 0.93F);
        const Catalog diagCat = MakeCatalog({MakeStar(991, diagDir, 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        Check(renderer->SetCatalog(diagCat).HasValue(), "S1 diagonal star catalog upload");
        ClearTarget(context.Get(), rt, bg);
        Check(renderer->Render(defaultCam, stripSettings, target).HasValue(), "S1 diagonal star strip render");
        ReadTargetPixels(context.Get(), rt, pixels);
        const Moments mDiag = ComputeMoments(pixels, 128, 128, bg, true);
        const auto expDiag = ProjectStar(diagDir, defaultCam, stripSettings, 128, 128);
        CheckNear(mDiag.MeanX, expDiag.CenterXPixels, 0.08, "S1 diagonal strip star centroid X matches ProjectStar");
        CheckNear(mDiag.MeanY, expDiag.CenterYPixels, 0.08, "S1 diagonal strip star centroid Y matches ProjectStar");
    }

    RunBenchmarkIntegrationChecks(device.Get(), context.Get());
    TestClassicPresentationAndBloom(device.Get(), context.Get());
    TestSoftHdrPipeline(device.Get(), context.Get());
    TestRealCatalogsAt1080p(device.Get(), context.Get());
    TestVisibleCountRefreshPolicy(device.Get(), context.Get());
    TestSoftZeroBloomFastPath(device.Get(), context.Get());

    std::cout << "D3D11RendererTests: checks=" << Checks << " failures=" << Failures << '\n';
    if (Failures != 0)
    {
        return 1;
    }
    return 0;
}
