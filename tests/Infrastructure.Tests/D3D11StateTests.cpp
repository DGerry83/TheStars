#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderStatistics.h"
#include "TheStars/D3D11/RenderTarget.h"

#include "Core/Rendering/StarProjection.h"
#include "Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h"
#include "Infrastructure/Rendering/D3D11/D3D11TestSeam.h"
#include "StarSplatShaders.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/StarRecord.h"

#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <wrl/client.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <numbers>
#include <optional>
#include <string>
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

static_assert(sizeof(TheStars::D3D11Renderer) == sizeof(std::unique_ptr<int>));

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;
using Testing::SetSimulatedRenderFailureForTesting;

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

LONG DeviceRefCount(ID3D11Device* device) noexcept
{
    const LONG afterAdd = device->AddRef();
    device->Release();
    return afterAdd - 1;
}

Vector3 NormalizedVec(float x, float y, float z)
{
    auto n = Vector3{x, y, z}.Normalized();
    return n.value_or(Vector3{0.0F, 0.0F, 1.0F});
}

StarRecord MakeStar(std::uint64_t id, Vector3 dir, float mag, Color3 color)
{
    StarRecord s{};
    s.Id = SourceRecordId{CatalogOrigin::Synthetic, id};
    s.DistancePc = std::nullopt;
    s.SpectralType = SpectralType::G;
    s.Flags = StarFlags::None;
    s.Direction = dir;
    s.ApparentMagnitude = mag;
    s.Color = color;
    s.TemperatureK = 5778.0F;
    return s;
}

Catalog MakeCatalog(const std::vector<StarRecord>& stars, EulerDegrees rot = {})
{
    CatalogMetadata meta{};
    meta.Origin = CatalogOrigin::Synthetic;
    meta.Rotation = rot;
    meta.HeroCount = 0;
    return Catalog(CatalogId{5, 5}, meta, stars);
}

RenderSettings ModeSettings(BloomMode mode)
{
    RenderSettings s{};
    s.Exposure = 0.0F;
    s.SizeMode = StarSizeMode::Legacy;
    s.LegacyPixelSigma = 2.0F;
    s.AngularSigma = 1.0F;
    s.Bloom = mode;
    s.BloomIntensity = 0.0F;
    s.BloomThreshold = 0.08F;
    s.Tonemapping = ToneMapping::Off;
    s.Output = OutputTransform::Linear;
    return s;
}

struct TargetFixture
{
    ComPtr<ID3D11Texture2D> Texture;
    ComPtr<ID3D11RenderTargetView> Rtv;
    ComPtr<ID3D11ShaderResourceView> Srv;
    ComPtr<ID3D11Texture2D> Staging;
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
};

bool CreateTargetFixture(ID3D11Device* device, std::uint32_t w, std::uint32_t h, bool withSrv, TargetFixture& out)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = static_cast<UINT>(D3D11_BIND_RENDER_TARGET | (withSrv ? D3D11_BIND_SHADER_RESOURCE : 0));

    auto tex = D3D11ResourceFactory::CreateTexture2D(device, desc, nullptr, "state.tex");
    if (!tex.HasValue()) return false;
    auto rtv = D3D11ResourceFactory::CreateRenderTargetView(device, tex.Value().Get(), nullptr, "state.rtv");
    if (!rtv.HasValue()) return false;
    out.Texture = std::move(tex).Value();
    out.Rtv = std::move(rtv).Value();
    if (withSrv)
    {
        auto srv = D3D11ResourceFactory::CreateShaderResourceView(device, out.Texture.Get(), nullptr, "state.srv");
        if (!srv.HasValue()) return false;
        out.Srv = std::move(srv).Value();
    }

    D3D11_TEXTURE2D_DESC sdesc = desc;
    sdesc.Usage = D3D11_USAGE_STAGING;
    sdesc.BindFlags = 0;
    sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    auto staging = D3D11ResourceFactory::CreateTexture2D(device, sdesc, nullptr, "state.staging");
    if (!staging.HasValue()) return false;
    out.Staging = std::move(staging).Value();
    out.Width = w;
    out.Height = h;
    return true;
}

void ClearTarget(ID3D11DeviceContext* context, const TargetFixture& rt, const float (&color)[4])
{
    context->ClearRenderTargetView(rt.Rtv.Get(), color);
}

bool ReadTarget(ID3D11DeviceContext* context, const TargetFixture& rt, std::vector<float>& out)
{
    out.resize(static_cast<std::size_t>(rt.Width) * rt.Height * 4);
    context->CopyResource(rt.Staging.Get(), rt.Texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(rt.Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)) || mapped.pData == nullptr)
    {
        return false;
    }
    const std::size_t rowBytes = static_cast<std::size_t>(rt.Width) * 4 * sizeof(float);
    for (std::uint32_t y = 0; y < rt.Height; ++y)
    {
        const auto* src = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
        std::memcpy(out.data() + static_cast<std::size_t>(y) * rt.Width * 4, src, rowBytes);
    }
    context->Unmap(rt.Staging.Get(), 0);
    return true;
}

double TotalRgb(const std::vector<float>& px)
{
    double sum = 0.0;
    for (std::size_t i = 0; i < px.size(); i += 4)
    {
        sum += static_cast<double>(px[i]) + px[i + 1] + px[i + 2];
    }
    return sum;
}

struct RmsResult
{
    double MeanX = 0.0;
    double MeanY = 0.0;
    double RmsX = 0.0;
};

RmsResult ComputeRms(const std::vector<float>& px, std::uint32_t w, std::uint32_t h, const float (&bg)[4])
{
    RmsResult r{};
    double wsum = 0.0, wx = 0.0, wy = 0.0;
    for (std::uint32_t y = 0; y < h; ++y)
    {
        for (std::uint32_t x = 0; x < w; ++x)
        {
            const std::size_t idx = (static_cast<std::size_t>(y) * w + x) * 4;
            const double weight = static_cast<double>(px[idx] - bg[0])
                + (px[idx + 1] - bg[1]) + (px[idx + 2] - bg[2]);
            const double cx = static_cast<double>(x) + 0.5;
            const double cy = static_cast<double>(y) + 0.5;
            wsum += weight;
            wx += weight * cx;
            wy += weight * cy;
        }
    }
    if (wsum <= 0.0) return r;
    r.MeanX = wx / wsum;
    r.MeanY = wy / wsum;
    double var = 0.0;
    for (std::uint32_t y = 0; y < h; ++y)
    {
        for (std::uint32_t x = 0; x < w; ++x)
        {
            const std::size_t idx = (static_cast<std::size_t>(y) * w + x) * 4;
            const double weight = static_cast<double>(px[idx] - bg[0])
                + (px[idx + 1] - bg[1]) + (px[idx + 2] - bg[2]);
            const double dx = static_cast<double>(x) + 0.5 - r.MeanX;
            var += weight * dx * dx;
        }
    }
    r.RmsX = std::sqrt(var / wsum);
    return r;
}

Vector3 DirectionForPixelShift(float dxPx, float dyPx, float fovRad, std::uint32_t w, std::uint32_t h)
{
    const float tanHalf = std::tan(fovRad * 0.5F);
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const float ndcX = dxPx / (0.5F * static_cast<float>(w));
    const float ndcY = -dyPx / (0.5F * static_cast<float>(h));
    return NormalizedVec(ndcX * tanHalf * aspect, ndcY * tanHalf, 1.0F);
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
    std::array<D3D11_RECT, 16> Scissors{};
    UINT ScissorCount = 0;
    ComPtr<ID3D11VertexShader> Vs;
    ComPtr<ID3D11PixelShader> Ps;
    ComPtr<ID3D11ComputeShader> Cs;
    ComPtr<ID3D11Buffer> CsCb0;
    ComPtr<ID3D11ShaderResourceView> CsSrv0;
    std::array<ComPtr<ID3D11UnorderedAccessView>, 5> CsUavs;
    ComPtr<ID3D11Buffer> VsCb0;
    ComPtr<ID3D11Buffer> PsCb0;
    ComPtr<ID3D11Buffer> VsCb1;
    ComPtr<ID3D11Buffer> PsCb1;
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> VsSrvs;
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> PsSrvs;
    ComPtr<ID3D11SamplerState> PsSampler0;
    ComPtr<ID3D11SamplerState> PsSampler1;
    ComPtr<ID3D11InputLayout> Layout;
    D3D11_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ComPtr<ID3D11Buffer> Vb0;
    UINT VbStride = 0;
    UINT VbOffset = 0;
    ComPtr<ID3D11Buffer> Vb1;
    UINT Vb1Stride = 0;
    UINT Vb1Offset = 0;
    ComPtr<ID3D11Buffer> Ib;
    DXGI_FORMAT IbFormat = DXGI_FORMAT_UNKNOWN;
    UINT IbOffset = 0;

    void Capture(ID3D11DeviceContext* context)
    {
        ID3D11RenderTargetView* rtvs[8] = {};
        ID3D11DepthStencilView* dsv = nullptr;
        context->OMGetRenderTargets(8, rtvs, &dsv);
        for (std::size_t i = 0; i < 8; ++i) Rtvs[i].Attach(rtvs[i]);
        Dsv.Attach(dsv);
        Blend.Reset();
        context->OMGetBlendState(Blend.GetAddressOf(), Factor.data(), &Mask);
        Depth.Reset();
        context->OMGetDepthStencilState(Depth.GetAddressOf(), &StencilRef);
        Raster.Reset();
        context->RSGetState(Raster.GetAddressOf());
        ViewportCount = 16;
        context->RSGetViewports(&ViewportCount, Viewports.data());
        ScissorCount = 16;
        context->RSGetScissorRects(&ScissorCount, Scissors.data());
        Vs.Reset();
        Ps.Reset();
        UINT cc = 0;
        context->VSGetShader(Vs.GetAddressOf(), nullptr, &cc);
        context->PSGetShader(Ps.GetAddressOf(), nullptr, &cc);
        Cs.Reset();
        context->CSGetShader(Cs.GetAddressOf(), nullptr, &cc);
        CsCb0.Reset();
        CsSrv0.Reset();
        context->CSGetConstantBuffers(0, 1, CsCb0.ReleaseAndGetAddressOf());
        context->CSGetShaderResources(0, 1, CsSrv0.ReleaseAndGetAddressOf());
        ID3D11UnorderedAccessView* csUavs[5] = {};
        context->CSGetUnorderedAccessViews(0, 5, csUavs);
        for (std::size_t i = 0; i < CsUavs.size(); ++i)
        {
            CsUavs[i].Attach(csUavs[i]);
        }
        VsCb0.Reset();
        PsCb0.Reset();
        VsCb1.Reset();
        PsCb1.Reset();
        context->VSGetConstantBuffers(0, 1, VsCb0.ReleaseAndGetAddressOf());
        context->PSGetConstantBuffers(0, 1, PsCb0.ReleaseAndGetAddressOf());
        context->VSGetConstantBuffers(1, 1, VsCb1.ReleaseAndGetAddressOf());
        context->PSGetConstantBuffers(1, 1, PsCb1.ReleaseAndGetAddressOf());
        ID3D11ShaderResourceView* vsSrvs[16] = {};
        ID3D11ShaderResourceView* psSrvs[16] = {};
        context->VSGetShaderResources(0, 16, vsSrvs);
        context->PSGetShaderResources(0, 16, psSrvs);
        for (std::size_t i = 0; i < 16; ++i)
        {
            VsSrvs[i].Attach(vsSrvs[i]);
            PsSrvs[i].Attach(psSrvs[i]);
        }
        PsSampler0.Reset();
        PsSampler1.Reset();
        context->PSGetSamplers(0, 1, PsSampler0.ReleaseAndGetAddressOf());
        context->PSGetSamplers(1, 1, PsSampler1.ReleaseAndGetAddressOf());
        Layout.Reset();
        context->IAGetInputLayout(Layout.GetAddressOf());
        context->IAGetPrimitiveTopology(&Topology);
        Vb0.Reset();
        Vb1.Reset();
        context->IAGetVertexBuffers(0, 1, Vb0.ReleaseAndGetAddressOf(), &VbStride, &VbOffset);
        context->IAGetVertexBuffers(1, 1, Vb1.ReleaseAndGetAddressOf(), &Vb1Stride, &Vb1Offset);
        Ib.Reset();
        context->IAGetIndexBuffer(Ib.ReleaseAndGetAddressOf(), &IbFormat, &IbOffset);
    }
};

bool StatesMatch(const StateSnapshot& a, const StateSnapshot& b)
{
    for (std::size_t i = 0; i < 8; ++i) if (a.Rtvs[i].Get() != b.Rtvs[i].Get()) return false;
    if (a.Dsv.Get() != b.Dsv.Get() || a.Blend.Get() != b.Blend.Get() || a.Mask != b.Mask) return false;
    for (int i = 0; i < 4; ++i) if (a.Factor[i] != b.Factor[i]) return false;
    if (a.Depth.Get() != b.Depth.Get() || a.StencilRef != b.StencilRef || a.Raster.Get() != b.Raster.Get()) return false;
    if (a.ViewportCount != b.ViewportCount || a.ScissorCount != b.ScissorCount) return false;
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
    for (UINT i = 0; i < a.ScissorCount; ++i)
    {
        if (a.Scissors[i].left != b.Scissors[i].left || a.Scissors[i].top != b.Scissors[i].top
            || a.Scissors[i].right != b.Scissors[i].right || a.Scissors[i].bottom != b.Scissors[i].bottom)
        {
            return false;
        }
    }
    if (a.Vs.Get() != b.Vs.Get() || a.Ps.Get() != b.Ps.Get() || a.Cs.Get() != b.Cs.Get()) return false;
    if (a.CsCb0.Get() != b.CsCb0.Get() || a.CsSrv0.Get() != b.CsSrv0.Get()) return false;
    for (std::size_t i = 0; i < a.CsUavs.size(); ++i) if (a.CsUavs[i].Get() != b.CsUavs[i].Get()) return false;
    if (a.VsCb0.Get() != b.VsCb0.Get() || a.PsCb0.Get() != b.PsCb0.Get()) return false;
    if (a.VsCb1.Get() != b.VsCb1.Get() || a.PsCb1.Get() != b.PsCb1.Get()) return false;
    for (std::size_t i = 0; i < 16; ++i)
    {
        if (a.VsSrvs[i].Get() != b.VsSrvs[i].Get() || a.PsSrvs[i].Get() != b.PsSrvs[i].Get()) return false;
    }
    if (a.PsSampler0.Get() != b.PsSampler0.Get() || a.PsSampler1.Get() != b.PsSampler1.Get()) return false;
    if (a.Layout.Get() != b.Layout.Get() || a.Topology != b.Topology) return false;
    if (a.Vb0.Get() != b.Vb0.Get() || a.VbStride != b.VbStride || a.VbOffset != b.VbOffset) return false;
    if (a.Vb1.Get() != b.Vb1.Get() || a.Vb1Stride != b.Vb1Stride || a.Vb1Offset != b.Vb1Offset) return false;
    if (a.Ib.Get() != b.Ib.Get() || a.IbFormat != b.IbFormat || a.IbOffset != b.IbOffset) return false;
    return true;
}

struct PoisonSet
{
    TargetFixture RtA;
    TargetFixture RtB;
    TargetFixture TargetTextureWithSrv;
    ComPtr<ID3D11Texture2D> DepthTex;
    ComPtr<ID3D11DepthStencilView> Dsv;
    ComPtr<ID3D11BlendState> Blend;
    ComPtr<ID3D11DepthStencilState> Depth;
    ComPtr<ID3D11RasterizerState> Raster;
    ComPtr<ID3D11Buffer> Vb;
    ComPtr<ID3D11Buffer> Ib;
    ComPtr<ID3D11Buffer> VsCb;
    ComPtr<ID3D11Buffer> PsCb;
    ComPtr<ID3D11Buffer> ExtraCb;
    ComPtr<ID3D11SamplerState> Sampler0;
    ComPtr<ID3D11SamplerState> Sampler1;
    ComPtr<ID3D11Texture2D> SrvTexA;
    ComPtr<ID3D11Texture2D> SrvTexB;
    ComPtr<ID3D11ShaderResourceView> SrvA;
    ComPtr<ID3D11ShaderResourceView> SrvB;
    ComPtr<ID3D11ComputeShader> Cs;
    ComPtr<ID3D11Buffer> CsUavBuffer;
    ComPtr<ID3D11UnorderedAccessView> CsUav;
};

bool BuildPoisonSet(ID3D11Device* device, PoisonSet& p)
{
    if (!CreateTargetFixture(device, 32, 32, false, p.RtA)
        || !CreateTargetFixture(device, 32, 32, false, p.RtB)
        || !CreateTargetFixture(device, 64, 64, true, p.TargetTextureWithSrv))
    {
        return false;
    }

    D3D11_TEXTURE2D_DESC dd{};
    dd.Width = 32;
    dd.Height = 32;
    dd.MipLevels = 1;
    dd.ArraySize = 1;
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.SampleDesc.Count = 1;
    dd.Usage = D3D11_USAGE_DEFAULT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    auto dt = D3D11ResourceFactory::CreateTexture2D(device, dd, nullptr, "p.depthTex");
    if (!dt.HasValue()) return false;
    p.DepthTex = std::move(dt).Value();
    if (FAILED(device->CreateDepthStencilView(p.DepthTex.Get(), nullptr, p.Dsv.GetAddressOf()))) return false;

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
    auto bl = D3D11ResourceFactory::CreateBlendState(device, bd, "p.blend");
    if (!bl.HasValue()) return false;
    p.Blend = std::move(bl).Value();

    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    ds.StencilEnable = TRUE;
    ds.StencilReadMask = 0xAA;
    ds.StencilWriteMask = 0x55;
    ds.FrontFace.StencilFailOp = D3D11_STENCIL_OP_REPLACE;
    ds.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    ds.FrontFace.StencilPassOp = D3D11_STENCIL_OP_INVERT;
    ds.FrontFace.StencilFunc = D3D11_COMPARISON_LESS;
    ds.BackFace = ds.FrontFace;
    auto dss = D3D11ResourceFactory::CreateDepthStencilState(device, ds, "p.ds");
    if (!dss.HasValue()) return false;
    p.Depth = std::move(dss).Value();

    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode = D3D11_FILL_WIREFRAME;
    rs.CullMode = D3D11_CULL_FRONT;
    rs.FrontCounterClockwise = TRUE;
    rs.DepthClipEnable = FALSE;
    auto rsr = D3D11ResourceFactory::CreateRasterizerState(device, rs, "p.rs");
    if (!rsr.HasValue()) return false;
    p.Raster = std::move(rsr).Value();

    D3D11_BUFFER_DESC vbDesc{};
    vbDesc.ByteWidth = 512;
    vbDesc.Usage = D3D11_USAGE_DEFAULT;
    vbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER;
    auto vb = D3D11ResourceFactory::CreateBuffer(device, vbDesc, nullptr, "p.vb");
    if (!vb.HasValue()) return false;
    p.Vb = std::move(vb).Value();
    p.Ib = p.Vb;

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = 64;
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    auto c1 = D3D11ResourceFactory::CreateBuffer(device, cbDesc, nullptr, "p.vscb");
    auto c2 = D3D11ResourceFactory::CreateBuffer(device, cbDesc, nullptr, "p.pscb");
    auto c3 = D3D11ResourceFactory::CreateBuffer(device, cbDesc, nullptr, "p.extracb");
    if (!c1.HasValue() || !c2.HasValue() || !c3.HasValue()) return false;
    p.VsCb = std::move(c1).Value();
    p.PsCb = std::move(c2).Value();
    p.ExtraCb = std::move(c3).Value();

    D3D11_SAMPLER_DESC sd0{};
    sd0.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd0.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR;
    sd0.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
    sd0.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
    sd0.ComparisonFunc = D3D11_COMPARISON_NEVER;
    auto sm0 = D3D11ResourceFactory::CreateSamplerState(device, sd0, "p.s0");
    if (!sm0.HasValue()) return false;
    p.Sampler0 = std::move(sm0).Value();
    sd0.Filter = D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR;
    auto sm1 = D3D11ResourceFactory::CreateSamplerState(device, sd0, "p.s1");
    if (!sm1.HasValue()) return false;
    p.Sampler1 = std::move(sm1).Value();

    D3D11_TEXTURE2D_DESC st{};
    st.Width = 16;
    st.Height = 16;
    st.MipLevels = 1;
    st.ArraySize = 1;
    st.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    st.SampleDesc.Count = 1;
    st.Usage = D3D11_USAGE_DEFAULT;
    st.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    auto stA = D3D11ResourceFactory::CreateTexture2D(device, st, nullptr, "p.stA");
    auto stB = D3D11ResourceFactory::CreateTexture2D(device, st, nullptr, "p.stB");
    if (!stA.HasValue() || !stB.HasValue()) return false;
    p.SrvTexA = std::move(stA).Value();
    p.SrvTexB = std::move(stB).Value();
    auto svA = D3D11ResourceFactory::CreateShaderResourceView(device, p.SrvTexA.Get(), nullptr, "p.srvA");
    auto svB = D3D11ResourceFactory::CreateShaderResourceView(device, p.SrvTexB.Get(), nullptr, "p.srvB");
    if (!svA.HasValue() || !svB.HasValue()) return false;
    p.SrvA = std::move(svA).Value();
    p.SrvB = std::move(svB).Value();

    auto cs = D3D11ResourceFactory::CreateComputeShader(
        device, kStarSplatScatterShader, kStarSplatScatterShaderSize, "p.cs");
    auto csBuffer = D3D11ResourceFactory::CreateStructuredBuffer(device, 4, 64, true, nullptr, "p.csBuffer");
    if (!cs.HasValue() || !csBuffer.HasValue()) return false;
    p.Cs = std::move(cs).Value();
    p.CsUavBuffer = std::move(csBuffer).Value();
    D3D11_UNORDERED_ACCESS_VIEW_DESC csUavDesc{};
    csUavDesc.Format = DXGI_FORMAT_UNKNOWN;
    csUavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    csUavDesc.Buffer.NumElements = 64;
    auto csUav = D3D11ResourceFactory::CreateUnorderedAccessView(
        device, p.CsUavBuffer.Get(), &csUavDesc, "p.csUav");
    if (!csUav.HasValue()) return false;
    p.CsUav = std::move(csUav).Value();
    return true;
}

void ApplyPoison(ID3D11DeviceContext* context, const PoisonSet& p, bool includeTargetSrvHazardSlots)
{
    ID3D11RenderTargetView* rtvs[8] = {};
    for (int i = 0; i < 8; ++i) rtvs[i] = (i % 2 == 0) ? p.RtA.Rtv.Get() : p.RtB.Rtv.Get();
    context->OMSetRenderTargets(8, rtvs, p.Dsv.Get());
    const float factor[4] = {0.125F, 0.25F, 0.5F, 0.75F};
    context->OMSetBlendState(p.Blend.Get(), factor, 0x0F0F0F0FU);
    context->OMSetDepthStencilState(p.Depth.Get(), 7);
    context->RSSetState(p.Raster.Get());
    const D3D11_VIEWPORT vps[2] = {
        {13.5F, 27.25F, 333.0F, 222.0F, 0.25F, 0.75F},
        {4.0F, 8.0F, 111.0F, 55.0F, 0.1F, 0.6F}};
    context->RSSetViewports(2, vps);
    const D3D11_RECT scissors[2] = {{3, 5, 40, 50}, {10, 12, 90, 99}};
    context->RSSetScissorRects(2, scissors);

    context->VSSetShader(nullptr, nullptr, 0);
    context->PSSetShader(nullptr, nullptr, 0);
    context->CSSetShader(p.Cs.Get(), nullptr, 0);
    ID3D11Buffer* csCb = p.ExtraCb.Get();
    context->CSSetConstantBuffers(0, 1, &csCb);
    ID3D11ShaderResourceView* csSrv = p.SrvA.Get();
    context->CSSetShaderResources(0, 1, &csSrv);
    ID3D11UnorderedAccessView* csUavs[5] = {p.CsUav.Get(), p.CsUav.Get(), p.CsUav.Get(), p.CsUav.Get(), p.CsUav.Get()};
    context->CSSetUnorderedAccessViews(0, 5, csUavs, nullptr);
    ID3D11Buffer* vsCb = p.VsCb.Get();
    ID3D11Buffer* psCb = p.PsCb.Get();
    context->VSSetConstantBuffers(0, 1, &vsCb);
    context->PSSetConstantBuffers(0, 1, &psCb);
    ID3D11Buffer* extraCb = p.ExtraCb.Get();
    context->VSSetConstantBuffers(1, 1, &extraCb);
    context->PSSetConstantBuffers(1, 1, &extraCb);
    ID3D11SamplerState* sm0 = p.Sampler0.Get();
    ID3D11SamplerState* sm1 = p.Sampler1.Get();
    context->PSSetSamplers(0, 1, &sm0);
    context->PSSetSamplers(1, 1, &sm1);

    ID3D11ShaderResourceView* vsSrvs[16] = {};
    ID3D11ShaderResourceView* psSrvs[16] = {};
    for (int i = 0; i < 16; ++i)
    {
        vsSrvs[i] = (i % 2 == 0) ? p.SrvA.Get() : p.SrvB.Get();
        psSrvs[i] = (i % 2 == 0) ? p.SrvB.Get() : p.SrvA.Get();
    }
    if (includeTargetSrvHazardSlots)
    {
        psSrvs[3] = p.TargetTextureWithSrv.Srv.Get();
        psSrvs[7] = p.TargetTextureWithSrv.Srv.Get();
    }
    context->VSSetShaderResources(0, 16, vsSrvs);
    context->PSSetShaderResources(0, 16, psSrvs);

    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ID3D11Buffer* vb0 = p.Vb.Get();
    ID3D11Buffer* vb1 = p.Vb.Get();
    const UINT stride0 = 16, off0 = 4, stride1 = 32, off1 = 8;
    context->IASetVertexBuffers(0, 1, &vb0, &stride0, &off0);
    context->IASetVertexBuffers(1, 1, &vb1, &stride1, &off1);
    context->IASetIndexBuffer(p.Ib.Get(), DXGI_FORMAT_R16_UINT, 2);
}

void TestStateRestorationAndHazard(
    ID3D11Device* device, ID3D11DeviceContext* context,
    ID3D11Device* otherDevice, const TargetFixture& otherRt, const TargetFixture& rtMain)
{
    PoisonSet poison;
    Check(BuildPoisonSet(device, poison), "state matrix poison set built");
    const RenderTarget normalTarget{rtMain.Rtv.Get(), rtMain.Width, rtMain.Height};
    const RenderTarget hazardTarget{poison.TargetTextureWithSrv.Rtv.Get(),
        poison.TargetTextureWithSrv.Width, poison.TargetTextureWithSrv.Height};
    const float bg[4] = {0.05F, 0.02F, 0.03F, 0.4F};

    const BloomMode modes[2] = {BloomMode::Classic, BloomMode::SoftHdr};
    for (BloomMode mode : modes)
    {
        auto rendererRes = D3D11Renderer::Create(device, context);
        Check(rendererRes.HasValue(), "state matrix renderer created");
        if (!rendererRes.HasValue()) continue;
        auto renderer = std::move(rendererRes).Value();
        Check(renderer->SetCatalog(MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})})).HasValue(),
            "state matrix set catalog");
        const RenderSettings settings = ModeSettings(mode);
        const char* modeTag = (mode == BloomMode::Classic) ? "Classic" : "SoftHdr";

        // 1) General poison state restoration on successful Render.
        renderer->ResizeTarget(normalTarget.Width, normalTarget.Height);
        ApplyPoison(context, poison, false);
        StateSnapshot beforeOk;
        beforeOk.Capture(context);
        Check(renderer->Render(Camera{}, settings, normalTarget).HasValue(), "poisoned success Render succeeds");
        StateSnapshot afterOk;
        afterOk.Capture(context);
        Check(StatesMatch(beforeOk, afterOk), "all touched state matches poison before/after success");

        // 2) SRV hazard restoration test: target texture SRV in PS slots 3 and 7 while another RTV bound.
        renderer->ResizeTarget(hazardTarget.Width, hazardTarget.Height);
        ApplyPoison(context, poison, true);
        StateSnapshot beforeHaz;
        beforeHaz.Capture(context);
        Check(beforeHaz.PsSrvs[3].Get() == poison.TargetTextureWithSrv.Srv.Get()
            && beforeHaz.PsSrvs[7].Get() == poison.TargetTextureWithSrv.Srv.Get(),
            "hazard precondition: target SRV bound in PS slots 3 and 7 before Render");
        Check(renderer->Render(Camera{}, settings, hazardTarget).HasValue(), "hazard Render succeeds");
        StateSnapshot afterHaz;
        afterHaz.Capture(context);
        const bool srvSlotsRestored = (afterHaz.PsSrvs[3].Get() == poison.TargetTextureWithSrv.Srv.Get())
            && (afterHaz.PsSrvs[7].Get() == poison.TargetTextureWithSrv.Srv.Get());
        std::cout << (srvSlotsRestored ? "INFO-SRV-HAZ-PASS " : "INFO-SRV-HAZ-FAIL ")
                  << modeTag << " slot3PtrMatch=" << (afterHaz.PsSrvs[3].Get() == poison.TargetTextureWithSrv.Srv.Get() ? 1 : 0)
                  << " slot7PtrMatch=" << (afterHaz.PsSrvs[7].Get() == poison.TargetTextureWithSrv.Srv.Get() ? 1 : 0) << '\n';
        Check(srvSlotsRestored, "SRV hazard: target SRV restored in PS slots 3 and 7 after Render");
        Check(StatesMatch(beforeHaz, afterHaz), "SRV hazard: full state snapshot matches after Render");

        // Restore non-hazard geometry before failure loop.
        renderer->ResizeTarget(normalTarget.Width, normalTarget.Height);

        struct FailureSpec
        {
            const char* Name;
            ErrorCode ExpectedCode;
            const char* ExpectedField;
            int Kind;
        };
        const FailureSpec failures[10] = {
            {"null RTV", ErrorCode::InvalidInput, "target.Rtv", 0},
            {"mismatched width", ErrorCode::InvalidInput, "target", 1},
            {"zero height", ErrorCode::InvalidInput, "target", 2},
            {"cross-device RTV", ErrorCode::InvalidInput, "target.Rtv", 3},
            {"non-orthonormal camera", ErrorCode::InvalidSettings, "camera.basis", 4},
            {"NaN FOV", ErrorCode::InvalidSettings, "camera.verticalFovRadians", 5},
            {"exposure out of range", ErrorCode::InvalidSettings, "render.exposure", 6},
            {"legacy sigma out of range", ErrorCode::InvalidSettings, "render.legacyPixelSigma", 7},
            {"invalid size mode enum", ErrorCode::InvalidSettings, "render.starSizeMode", 8},
            {"invalid bloom enum", ErrorCode::InvalidSettings, "render.bloomMode", 9},
        };

        int failChecksPassed = 0;
        for (const FailureSpec& fs : failures)
        {
            ApplyPoison(context, poison, false);
            StateSnapshot b;
            b.Capture(context);
            std::vector<float> targetBeforePx, targetAfterPx;
            ReadTarget(context, rtMain, targetBeforePx);
            const uint64_t seqBefore = renderer->GetStatistics().FrameSequence;

            Camera c{};
            RenderTarget t = normalTarget;
            RenderSettings s = settings;
            switch (fs.Kind)
            {
                case 0: t.Rtv = nullptr; break;
                case 1: t.Width += 1; break;
                case 2: t.Height = 0; break;
                case 3: t.Rtv = otherRt.Rtv.Get(); break;
                case 4: c.Right = Vector3{0.5F, 0.0F, 0.0F}; break;
                case 5: c.VerticalFovRadians = std::numeric_limits<float>::quiet_NaN(); break;
                case 6: s.Exposure = 20.0F; break;
                case 7: s.LegacyPixelSigma = 10.0F; break;
                case 8: s.SizeMode = static_cast<StarSizeMode>(9); break;
                case 9: s.Bloom = static_cast<BloomMode>(99); break;
                default: break;
            }

            auto res = renderer->Render(c, s, t);
            StateSnapshot a;
            a.Capture(context);
            ReadTarget(context, rtMain, targetAfterPx);

            const bool codeOk = res.HasError() && res.Error().Code == fs.ExpectedCode;
            const bool fieldOk = res.HasError() && res.Error().Field.has_value()
                && *res.Error().Field == fs.ExpectedField;
            const bool stateOk = StatesMatch(b, a);
            const bool seqOk = renderer->GetStatistics().FrameSequence == seqBefore;
            const bool pxOk = (targetBeforePx == targetAfterPx);
            if (codeOk && fieldOk && stateOk && seqOk && pxOk)
            {
                ++failChecksPassed;
            }
            else
            {
                std::cerr << "early failure detail mode=" << modeTag << " case=" << fs.Name
                          << " codeOk=" << codeOk << " fieldOk=" << fieldOk
                          << " stateOk=" << stateOk << " seqOk=" << seqOk << " pxOk=" << pxOk << '\n';
            }
        }
        Check(failChecksPassed == 10, "all 10 early-failure cases per mode restore state, sequence, and target pixels with exact codes/fields");
        (void)otherDevice;
    }

    // Clean OM bindings after poison loops.
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->Flush();
}

void TestCreateAndUploadFailures(
    ID3D11Device* device, ID3D11DeviceContext* context,
    ID3D11Device* otherDevice, ID3D11DeviceContext* otherContext)
{
    context->Flush();
    const LONG refBaseline = DeviceRefCount(device);

    {
        auto rNullDev = D3D11Renderer::Create(nullptr, context);
        Check(rNullDev.HasError() && rNullDev.Error().Code == ErrorCode::InvalidInput
            && rNullDev.Error().Field.has_value() && *rNullDev.Error().Field == "device", "Create null device InvalidInput device field");
        auto rNullCtx = D3D11Renderer::Create(device, nullptr);
        Check(rNullCtx.HasError() && rNullCtx.Error().Field.has_value() && *rNullCtx.Error().Field == "immediateContext",
            "Create null context InvalidInput immediateContext field");

        ComPtr<ID3D11DeviceContext> deferred;
        if (SUCCEEDED(device->CreateDeferredContext(0, deferred.GetAddressOf())) && deferred != nullptr)
        {
            auto rDef = D3D11Renderer::Create(device, deferred.Get());
            Check(rDef.HasError() && rDef.Error().Code == ErrorCode::InvalidInput
                && rDef.Error().Field.has_value() && *rDef.Error().Field == "immediateContext", "Create deferred context rejected InvalidInput");
        }
        auto rMismatch = D3D11Renderer::Create(device, otherContext);
        Check(rMismatch.HasError() && rMismatch.Error().Code == ErrorCode::InvalidInput, "Create mismatched device/context rejected InvalidInput");
        (void)otherDevice;
    }
    context->Flush();
    Check(DeviceRefCount(device) == refBaseline, "Create failure paths leave device COM refcount unchanged");

    auto rr = D3D11Renderer::Create(device, context);
    Check(rr.HasValue(), "upload failure test renderer created");
    if (!rr.HasValue()) return;
    auto r = std::move(rr).Value();
    Check(r->ResizeTarget(64, 64).HasValue(), "upload test ResizeTarget 64");

    TargetFixture rt;
    Check(CreateTargetFixture(device, 64, 64, false, rt), "upload test target fixture");
    const RenderTarget target{rt.Rtv.Get(), 64, 64};
    const float bg[4] = {0.02F, 0.03F, 0.04F, 0.5F};

    for (BloomMode mode : {BloomMode::Classic, BloomMode::SoftHdr})
    {
        RenderSettings settings = ModeSettings(mode);
        const Catalog good = MakeCatalog({
            MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}),
            MakeStar(2, NormalizedVec(0.2F, 0.0F, 1.0F), 1.0F, Color3{0.8F, 1.0F, 0.6F})});
        Check(r->SetCatalog(good).HasValue(), "upload baseline SetCatalog succeeds");
        ClearTarget(context, rt, bg);
        Check(r->Render(Camera{}, settings, target).HasValue(), "upload baseline Render succeeds");
        std::vector<float> baselinePx;
        ReadTarget(context, rt, baselinePx);
        const uint64_t starCountBefore = r->GetStatistics().CatalogStarCount;

        StarRecord badTemp = MakeStar(3, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F});
        badTemp.TemperatureK = -5.0F;
        StarRecord badCol = MakeStar(4, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{-1.0F, 0.5F, 1.0F});
        StarRecord badDir = MakeStar(5, Vector3{0.5F, 0.5F, 0.5F}, 0.0F, Color3{1.0F, 1.0F, 1.0F});
        const Catalog badCats[4] = {
            MakeCatalog({badTemp}),
            MakeCatalog({badCol}),
            MakeCatalog({badDir}),
            MakeCatalog({MakeStar(6, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})}, EulerDegrees{0.0F, 370.0F, 0.0F})};
        int preserved = 0;
        for (const Catalog& bad : badCats)
        {
            auto sr = r->SetCatalog(bad);
            ClearTarget(context, rt, bg);
            auto rr2 = r->Render(Camera{}, settings, target);
            std::vector<float> px;
            ReadTarget(context, rt, px);
            if (sr.HasError() && sr.Error().Code == ErrorCode::InvalidField && rr2.HasValue() && px == baselinePx)
            {
                ++preserved;
            }
        }
        Check(preserved == 4, "4 invalid SetCatalog cases preserve prior GPU catalog pixels bit-identically");
        Check(r->GetStatistics().CatalogStarCount == starCountBefore, "failed SetCatalog leaves CatalogStarCount unchanged");

        auto rzW = r->ResizeTarget(0, 64);
        auto rzH = r->ResizeTarget(64, 0);
        Check(rzW.HasError() && rzW.Error().Code == ErrorCode::InvalidInput
            && rzW.Error().Field.has_value() && *rzW.Error().Field == "width"
            && rzH.HasError() && rzH.Error().Field.has_value() && *rzH.Error().Field == "height",
            "ResizeTarget zero dims InvalidInput width/height fields");
        ClearTarget(context, rt, bg);
        Check(r->Render(Camera{}, settings, target).HasValue(), "prior geometry preserved after zero-dim resize failures");

        context->Flush();
        const LONG refBeforeBigResize = DeviceRefCount(device);
        auto bigFail = r->ResizeTarget((std::numeric_limits<std::uint32_t>::max)(), 64);
        context->Flush();
        Check(bigFail.HasError() && bigFail.Error().Code == ErrorCode::RenderInitializationFailed
            && bigFail.Error().PlatformCode.has_value()
            && FAILED(static_cast<HRESULT>(*bigFail.Error().PlatformCode)),
            "real invalid D3D11 ResizeTarget(UINT32_MAX) fails with RenderInitializationFailed and failed PlatformCode");
        Check(DeviceRefCount(device) == refBeforeBigResize, "failed real resize leaves device COM refcount unchanged");
        ClearTarget(context, rt, bg);
        Check(r->Render(Camera{}, settings, target).HasValue(), "prior geometry renders after failed real resize");
        std::vector<float> afterBigFailPx;
        ReadTarget(context, rt, afterBigFailPx);
        Check(afterBigFailPx == baselinePx, "failed real resize preserved prior catalog and target geometry (bit-identical pixels)");
    }

    r.reset();
    context->Flush();
    {
        context->Flush();
        Sleep(100);
        const LONG afterRefs1 = DeviceRefCount(device);
        LONG afterRefs2 = afterRefs1;
        {
            auto r2 = std::move(D3D11Renderer::Create(device, context)).Value();
            r2->SetCatalog(MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})}));
            r2->ResizeTarget(64, 64);
            ClearTarget(context, rt, bg);
            r2->Render(Camera{}, ModeSettings(BloomMode::Classic), target);
        }
        context->Flush();
        Sleep(50);
        afterRefs2 = DeviceRefCount(device);
        std::cout << "C25TeardownSteadyPoolRefs preFirstCreate=" << refBaseline << " afterFirstCycle=" << afterRefs1 << " afterSecondCycle=" << afterRefs2 << '\n';
        Check(afterRefs1 == afterRefs2, "second create-render-destroy cycle returns to post-warmup device COM refcount (steady-state pool, no per-instance leak)");
    }
}

void TestPsfBothPaths(ID3D11Device* device, ID3D11DeviceContext* context)
{
    const float zeroBg[4] = {0.0F, 0.0F, 0.0F, 0.0F};

    for (BloomMode mode : {BloomMode::Classic, BloomMode::SoftHdr})
    {
        const char* tag = (mode == BloomMode::Classic) ? "Classic" : "SoftHdr";
        auto rr = D3D11Renderer::Create(device, context);
        Check(rr.HasValue(), "PSF renderer created");
        if (!rr.HasValue()) continue;
        auto r = std::move(rr).Value();

        // Angular tangent sizing at unclamped sigmas: 1 vs 2 arcmin at FOV=0.2 on 512x512.
        TargetFixture rt512;
        Check(CreateTargetFixture(device, 512, 512, false, rt512), "512x512 angular fixture");
        Check(r->ResizeTarget(512, 512).HasValue(), "PSF ResizeTarget 512");
        Camera angCam{};
        angCam.VerticalFovRadians = 0.2F;
        RenderSettings angS = ModeSettings(mode);
        angS.SizeMode = StarSizeMode::Angular;
        angS.AngularSigma = 1.0F;

        Check(r->SetCatalog(MakeCatalog({MakeStar(10, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})})).HasValue(), "PSF set center star");
        ClearTarget(context, rt512, zeroBg);
        Check(r->Render(angCam, angS, {rt512.Rtv.Get(), 512, 512}).HasValue(), "angular 1 arcmin render succeeds");
        std::vector<float> px1, px2;
        ReadTarget(context, rt512, px1);
        const double expectedSigma1 = (1.0 * (3.14159265358979323846 / 10800.0) * 512.0) / (2.0 * std::tan(0.1));
        CheckNear(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, angCam, angS, 512, 512).SigmaPixels, expectedSigma1, 1e-4, "CPU ProjectStar sigma1 tangent value");
        const RmsResult rms1 = ComputeRms(px1, 512, 512, zeroBg);

        angS.AngularSigma = 2.0F;
        ClearTarget(context, rt512, zeroBg);
        Check(r->Render(angCam, angS, {rt512.Rtv.Get(), 512, 512}).HasValue(), "angular 2 arcmin render succeeds");
        ReadTarget(context, rt512, px2);
        const RmsResult rms2 = ComputeRms(px2, 512, 512, zeroBg);
        const double expectedSigma2 = 2.0 * expectedSigma1;
        CheckNear(rms1.RmsX, expectedSigma1, expectedSigma1 * 0.04, "angular measured RMS sigma matches 1 arcmin formula (within 4%)");
        CheckNear(rms2.RmsX, expectedSigma2, expectedSigma2 * 0.04, "angular measured RMS sigma matches 2 arcmin formula (within 4%)");
        CheckNear(rms2.RmsX / rms1.RmsX, 2.0, 0.08, "angular RMS ratio sigma(2)/sigma(1) ~ 2.0 on both paths");
        std::cout << "C25Angular mode=" << tag << " expectedSigma1=" << expectedSigma1 << " rms1=" << rms1.RmsX
                  << " rms2=" << rms2.RmsX << '\n';

        // Legacy pixel sizing, flux conservation, overlap linearity/energy on 128x128.
        TargetFixture rt128;
        Check(CreateTargetFixture(device, 128, 128, false, rt128), "128x128 PSF fixture");
        Check(r->ResizeTarget(128, 128).HasValue(), "PSF ResizeTarget 128");
        RenderSettings legS = ModeSettings(mode);
        legS.LegacyPixelSigma = 1.0F;
        ClearTarget(context, rt128, zeroBg);
        r->Render(Camera{}, legS, {rt128.Rtv.Get(), 128, 128});
        std::vector<float> lp1, lp3;
        ReadTarget(context, rt128, lp1);
        legS.LegacyPixelSigma = 3.0F;
        ClearTarget(context, rt128, zeroBg);
        r->Render(Camera{}, legS, {rt128.Rtv.Get(), 128, 128});
        ReadTarget(context, rt128, lp3);
        const double rmsL1 = ComputeRms(lp1, 128, 128, zeroBg).RmsX;
        const double rmsL3 = ComputeRms(lp3, 128, 128, zeroBg).RmsX;
        CheckNear(rmsL1, 1.0, 0.04, "legacy measured RMS sigma ~ 1.0");
        CheckNear(rmsL3, 3.0, 0.1, "legacy measured RMS sigma ~ 3.0");
        CheckNear(rmsL3 / rmsL1, 3.0, 0.12, "legacy sigma ratio 3 within tolerance");

        legS.LegacyPixelSigma = 0.5F;
        ClearTarget(context, rt128, zeroBg);
        r->Render(Camera{}, legS, {rt128.Rtv.Get(), 128, 128});
        std::vector<float> f05, f4;
        ReadTarget(context, rt128, f05);
        legS.LegacyPixelSigma = 4.0F;
        ClearTarget(context, rt128, zeroBg);
        r->Render(Camera{}, legS, {rt128.Rtv.Get(), 128, 128});
        ReadTarget(context, rt128, f4);
        CheckNear(TotalRgb(f05), TotalRgb(f4), 0.04 * TotalRgb(f4), "flux conserved across legacy sigma 0.5 vs 4.0 (4% band)");

        const float camFov = 1.04719755F;
        const Catalog catA = MakeCatalog({MakeStar(20, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        const Catalog catB = MakeCatalog({MakeStar(21, DirectionForPixelShift(4.0F, 0.0F, camFov, 128, 128), 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        const Catalog catAB = MakeCatalog({
            MakeStar(20, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}),
            MakeStar(21, DirectionForPixelShift(4.0F, 0.0F, camFov, 128, 128), 0.0F, Color3{1.0F, 1.0F, 1.0F})});

        RenderSettings ovS = ModeSettings(mode);
        ovS.LegacyPixelSigma = 2.0F;
        std::vector<float> imgA, imgB, imgAB;
        r->SetCatalog(catA);
        ClearTarget(context, rt128, zeroBg);
        r->Render(Camera{}, ovS, {rt128.Rtv.Get(), 128, 128});
        ReadTarget(context, rt128, imgA);
        r->SetCatalog(catB);
        ClearTarget(context, rt128, zeroBg);
        r->Render(Camera{}, ovS, {rt128.Rtv.Get(), 128, 128});
        ReadTarget(context, rt128, imgB);
        r->SetCatalog(catAB);
        ClearTarget(context, rt128, zeroBg);
        r->Render(Camera{}, ovS, {rt128.Rtv.Get(), 128, 128});
        ReadTarget(context, rt128, imgAB);

        float maxLinearErr = 0.0F;
        for (std::size_t i = 0; i < imgAB.size(); i += 4)
        {
            for (int ch = 0; ch < 3; ++ch)
            {
                const float err = std::fabs(imgAB[i + ch] - (imgA[i + ch] + imgB[i + ch]));
                if (err > maxLinearErr) maxLinearErr = err;
            }
        }
        Check(maxLinearErr < 0.001F, "overlap linearity with Intensity=0 within R11G11B10 precision (both paths)");

        ovS.BloomIntensity = 0.5F;
        ovS.BloomThreshold = 0.08F;
        auto renderEnergy = [&](const Catalog& c) -> double
        {
            r->SetCatalog(c);
            ClearTarget(context, rt128, zeroBg);
            r->Render(Camera{}, ovS, {rt128.Rtv.Get(), 128, 128});
            std::vector<float> tmp;
            ReadTarget(context, rt128, tmp);
            return TotalRgb(tmp);
        };
        const double eA = renderEnergy(catA);
        const double eB = renderEnergy(catB);
        const double eAB = renderEnergy(catAB);
        std::cout << "C25OverlapEnergy mode=" << tag << " eA=" << eA << " eB=" << eB << " eAB=" << eAB
                  << " ratio=" << (eAB / (eA + eB)) << " linearMaxErr=" << maxLinearErr << '\n';
        Check(eAB >= 0.9 * (eA + eB) && eAB > eA && eAB > eB, "overlap with positive bloom retains both star contributions (no lost energy)");

        r.reset();
    }

    // Default RenderSettings{} (C05 SoftHdr/ACES/Srgb defaults) renders without any overrides.
    auto dr = D3D11Renderer::Create(device, context);
    Check(dr.HasValue(), "default settings renderer created");
    if (dr.HasValue())
    {
        auto r = std::move(dr).Value();
        Check(r->SetCatalog(MakeCatalog({MakeStar(99, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})})).HasValue(), "default settings set catalog");
        Check(r->ResizeTarget(128, 128).HasValue(), "default settings resize");
        TargetFixture rtDef;
        Check(CreateTargetFixture(device, 128, 128, false, rtDef), "default settings target fixture");
        const float bgAlpha[4] = {0.0F, 0.0F, 0.0F, 0.3F};
        ClearTarget(context, rtDef, bgAlpha);
        const RenderSettings defaultSettings{};
        Check(defaultSettings.Bloom == BloomMode::SoftHdr && defaultSettings.Tonemapping == ToneMapping::ACES
            && defaultSettings.Output == OutputTransform::Srgb, "C05 default presentation values intact");
        Check(r->Render(Camera{}, defaultSettings, {rtDef.Rtv.Get(), 128, 128}).HasValue(), "default RenderSettings{} Render succeeds with no overrides");
        std::vector<float> px;
        ReadTarget(context, rtDef, px);
        bool alphaOk = true;
        for (std::size_t i = 0; i < px.size(); i += 4) alphaOk = alphaOk && (px[i + 3] == 0.3F);
        Check(alphaOk && TotalRgb(px) > 0.0, "default settings render preserves alpha and draws stars");
    }
}

void TestSimulatedRemovalAndRecreation(ID3D11Device* device, ID3D11DeviceContext* context)
{
    std::cout << "deviceRemovalMode=SIMULATED_PER_INSTANCE_SEAM_NO_REAL_GPU_RESET\n";
    std::cout << "realD3D11Faults=INVALID_INPUT_REQUESTS_ONLY_NO_RESET_TRIGGERED\n";
    std::cout << "removalHresultHex removed=0x" << std::hex << static_cast<unsigned long>(DXGI_ERROR_DEVICE_REMOVED)
              << " reset=0x" << static_cast<unsigned long>(DXGI_ERROR_DEVICE_RESET)
              << " hung=0x" << static_cast<unsigned long>(DXGI_ERROR_DEVICE_HUNG) << std::dec << '\n';

    const long removalCodes[3] = {
        static_cast<long>(DXGI_ERROR_DEVICE_REMOVED),
        static_cast<long>(DXGI_ERROR_DEVICE_RESET),
        static_cast<long>(DXGI_ERROR_DEVICE_HUNG)};

    TargetFixture rt;
    Check(CreateTargetFixture(device, 64, 64, false, rt), "removal test target fixture");
    const RenderTarget target{rt.Rtv.Get(), 64, 64};
    const float bg[4] = {0.02F, 0.03F, 0.01F, 0.6F};

    RenderSettings settings = ModeSettings(BloomMode::SoftHdr);
    settings.BloomIntensity = 0.5F;
    settings.Tonemapping = ToneMapping::ACES;
    settings.Output = OutputTransform::Srgb;
    const Catalog cat = MakeCatalog({
        MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}),
        MakeStar(2, NormalizedVec(0.25F, 0.1F, 1.0F), 1.0F, Color3{0.7F, 0.9F, 1.0F})});

    PoisonSet poison;
    Check(BuildPoisonSet(device, poison), "removal state poison set built");

    std::vector<float> referencePixels;
    {
        auto refR = std::move(D3D11Renderer::Create(device, context)).Value();
        refR->SetCatalog(cat);
        refR->ResizeTarget(64, 64);
        ClearTarget(context, rt, bg);
        Check(refR->Render(Camera{}, settings, target).HasValue(), "reference clean render before simulated removals");
        ReadTarget(context, rt, referencePixels);
        refR.reset();
        context->Flush();
    }

    for (long simHr : removalCodes)
    {
        context->Flush();
        const LONG refBeforeInstance = DeviceRefCount(device);
        uint64_t seqAtFailure = 0;
        {
            auto rr = D3D11Renderer::Create(device, context);
            Check(rr.HasValue(), "simulated removal instance created");
            if (!rr.HasValue()) continue;
            auto r = std::move(rr).Value();
            r->SetCatalog(cat);
            r->ResizeTarget(64, 64);
            ClearTarget(context, rt, bg);
            Check(r->Render(Camera{}, settings, target).HasValue(), "pre-removal baseline render on instance succeeds");
            ClearTarget(context, rt, bg);
            seqAtFailure = r->GetStatistics().FrameSequence;
            const uint64_t catCountBefore = r->GetStatistics().CatalogStarCount;

            SetSimulatedRenderFailureForTesting(r.get(), simHr);
            ApplyPoison(context, poison, false);
            StateSnapshot beforeSim;
            beforeSim.Capture(context);
            std::vector<float> rtBeforePx, rtAfterPx;
            ReadTarget(context, rt, rtBeforePx);

            auto simRes = r->Render(Camera{}, settings, target);
            StateSnapshot afterSim;
            afterSim.Capture(context);
            ReadTarget(context, rt, rtAfterPx);

            const bool exactCodeAndHr = simRes.HasError() && simRes.Error().Code == ErrorCode::DeviceRemoved
                && simRes.Error().PlatformCode.has_value() && static_cast<long>(*simRes.Error().PlatformCode) == simHr;
            Check(exactCodeAndHr, "simulated removal maps to DeviceRemoved with exact injected PlatformCode HRESULT");
            Check(StatesMatch(beforeSim, afterSim), "simulated removal Render restores all poisoned caller state");
            Check(r->GetStatistics().FrameSequence == seqAtFailure && rtBeforePx == rtAfterPx,
                "simulated removal failure publishes no partial frame or target pixel changes");

            // Clear seam injection; latch must persist and block all rendering/state upload until recreation.
            SetSimulatedRenderFailureForTesting(r.get(), 0);
            auto afterClearRender = r->Render(Camera{}, settings, target);
            auto afterClearSetCat = r->SetCatalog(cat);
            auto afterClearResize = r->ResizeTarget(64, 64);
            Check(afterClearRender.HasError() && afterClearRender.Error().Code == ErrorCode::DeviceRemoved
                && afterClearRender.Error().PlatformCode.has_value()
                && static_cast<long>(*afterClearRender.Error().PlatformCode) == simHr,
                "DeviceRemoved latch persists after clearing simulation hook (requires recreation)");
            Check(afterClearSetCat.HasError() && afterClearSetCat.Error().Code == ErrorCode::DeviceRemoved
                && afterClearResize.HasError() && afterClearResize.Error().Code == ErrorCode::DeviceRemoved,
                "SetCatalog and ResizeTarget also return DeviceRemoved on removed renderer instance");
            Check(r->GetStatistics().FrameSequence == seqAtFailure
                && r->GetStatistics().CatalogStarCount == catCountBefore,
                "blocked post-removal calls leave statistics/catalog counts unchanged");

            r.reset();
        }
        context->Flush();
        Check(DeviceRefCount(device) == refBeforeInstance, "teardown after latched simulated removal restores device COM refcount baseline");

        // Caller-directed recreation via public factory.
        {
            auto nr = D3D11Renderer::Create(device, context);
            Check(nr.HasValue(), "caller-directed recreation via D3D11Renderer::Create succeeds");
            if (nr.HasValue())
            {
                auto rNew = std::move(nr).Value();
                Check(rNew->GetStatistics().FrameSequence == 0 && !rNew->GetStatistics().CountsValid,
                    "recreated instance starts with fresh default statistics (no stale state)");
                Check(rNew->SetCatalog(cat).HasValue() && rNew->ResizeTarget(64, 64).HasValue(),
                    "recreated instance accepts catalog and target geometry");
                ClearTarget(context, rt, bg);
                Check(rNew->Render(Camera{}, settings, target).HasValue(), "recreated instance renders after simulated removal");
                std::vector<float> newPixels;
                ReadTarget(context, rt, newPixels);
                Check(newPixels == referencePixels, "recreated instance renders bit-identical to pre-removal reference (no stale state)");
            }
        }
        context->Flush();
        Check(DeviceRefCount(device) == refBeforeInstance, "recreated instance teardown also returns to baseline COM refcount");
    }

    // Non-removal simulated HRESULT maps to RenderInitializationFailed and does NOT latch DeviceLost.
    {
        auto r = std::move(D3D11Renderer::Create(device, context)).Value();
        r->SetCatalog(cat);
        r->ResizeTarget(64, 64);
        SetSimulatedRenderFailureForTesting(r.get(), static_cast<long>(E_FAIL));
        ClearTarget(context, rt, bg);
        auto e1 = r->Render(Camera{}, settings, target);
        auto e2 = r->Render(Camera{}, settings, target);
        SetSimulatedRenderFailureForTesting(r.get(), 0);
        ClearTarget(context, rt, bg);
        auto afterClear = r->Render(Camera{}, settings, target);
        Check(e1.HasError() && e1.Error().Code == ErrorCode::RenderInitializationFailed
            && e2.HasError() && e2.Error().Code == ErrorCode::RenderInitializationFailed,
            "non-removal E_FAIL seam maps to RenderInitializationFailed (not DeviceRemoved)");
        Check(afterClear.HasValue() && r->GetStatistics().FrameSequence == 1,
            "non-removal E_FAIL failure does not latch DeviceLost (recovers on next valid Render)");
    }
}

void ReadInfoQueueSeverities(ID3D11InfoQueue* iq, std::array<std::uint64_t, 5>& outCounts)
{
    outCounts = {0, 0, 0, 0, 0};
    if (iq == nullptr) return;
    const UINT64 total = iq->GetNumStoredMessages();
    std::vector<std::uint8_t> storage;
    for (UINT64 i = 0; i < total; ++i)
    {
        SIZE_T bytes = 0;
        if (FAILED(iq->GetMessage(i, nullptr, &bytes)) || bytes < sizeof(D3D11_MESSAGE))
        {
            continue;
        }
        storage.resize(bytes);
        if (SUCCEEDED(iq->GetMessage(i, reinterpret_cast<D3D11_MESSAGE*>(storage.data()), &bytes)))
        {
            const auto* msg = reinterpret_cast<const D3D11_MESSAGE*>(storage.data());
            const int sev = static_cast<int>(msg->Severity);
            if (sev >= 0 && sev < 5) outCounts[static_cast<std::size_t>(sev)] += 1;
        }
    }
}

void TestSteadyStateAllocationAndRefcounts(
    ID3D11Device* device, ID3D11DeviceContext* context, ID3D11InfoQueue* infoQueue)
{
    if (infoQueue != nullptr) infoQueue->ClearStoredMessages();

    TargetFixture rt;
    Check(CreateTargetFixture(device, 64, 64, false, rt), "allocation loop fixture");
    const RenderTarget target{rt.Rtv.Get(), 64, 64};
    const Catalog cat = MakeCatalog({
        MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F}),
        MakeStar(2, NormalizedVec(0.3F, 0.2F, 1.0F), 0.5F, Color3{0.8F, 1.0F, 0.9F})});

    auto rr = D3D11Renderer::Create(device, context);
    Check(rr.HasValue(), "steady-state allocation renderer created");
    if (!rr.HasValue()) return;
    auto r = std::move(rr).Value();
    r->SetCatalog(cat);
    r->ResizeTarget(64, 64);

    std::array<RenderSettings, 5> variants{};
    variants[0] = ModeSettings(BloomMode::Classic);
    variants[1] = ModeSettings(BloomMode::Classic);
    variants[1].Tonemapping = ToneMapping::ACES;
    variants[1].Output = OutputTransform::Srgb;
    variants[1].BloomIntensity = 0.5F;
    variants[2] = ModeSettings(BloomMode::SoftHdr);
    variants[3] = ModeSettings(BloomMode::SoftHdr);
    variants[3].Tonemapping = ToneMapping::ACES;
    variants[3].Output = OutputTransform::Srgb;
    variants[3].BloomIntensity = 0.5F;
    variants[4] = RenderSettings{}; // C05 defaults

    for (std::size_t v = 0; v < variants.size(); ++v)
    {
        for (int i = 0; i < 10; ++i) r->Render(Camera{}, variants[v], target);
        context->Flush();
        const LONG ref0 = DeviceRefCount(device);
        const uint64_t seq0 = r->GetStatistics().FrameSequence;
        TAllocationCount = 0;
        TCountAllocations = true;
        for (int i = 0; i < 200; ++i) r->Render(Camera{}, variants[v], target);
        TCountAllocations = false;
        context->Flush();
        Check(TAllocationCount == 0, "zero thread_local C++ heap allocations over 200 steady-state Render calls (variant)");
        Check(DeviceRefCount(device) == ref0, "device COM refcount stable over 200 steady-state renders (variant)");
        Check(r->GetStatistics().FrameSequence == seq0 + 200, "FrameSequence advances +200 over steady-state loop (variant)");
    }

    // Simulated-removal loops inside clean InfoQueue window (no real invalid D3D11 calls).
    context->Flush();
    const LONG refBeforeSimLoops = DeviceRefCount(device);
    int simLoopsOk = 0;
    for (int i = 0; i < 30; ++i)
    {
        {
            auto ir = std::move(D3D11Renderer::Create(device, context)).Value();
            ir->ResizeTarget(64, 64);
            SetSimulatedRenderFailureForTesting(ir.get(), static_cast<long>(DXGI_ERROR_DEVICE_REMOVED));
            auto res = ir->Render(Camera{}, variants[0], target);
            if (res.HasError() && res.Error().Code == ErrorCode::DeviceRemoved) ++simLoopsOk;
        }
        context->Flush();
    }
    Check(simLoopsOk == 30 && DeviceRefCount(device) == refBeforeSimLoops,
        "30 create-simulated-removal-destroy loops return DeviceRemoved and restore device COM refcount baseline");

    // CPU-only repeated failure loops on ONE instance (non-removal errors never latch and never touch real D3D11 invalid calls).
    context->Flush();
    const LONG refBeforeCpuFailLoops = DeviceRefCount(device);
    int cpuFailsOk = 0;
    const uint64_t catStarsBefore = r->GetStatistics().CatalogStarCount;
    for (int i = 0; i < 50; ++i)
    {
        const Catalog bad = MakeCatalog({MakeStar(1, Vector3{3.0F, 0.0F, 0.0F}, 0.0F, Color3{1.0F, 1.0F, 1.0F})});
        auto s = r->SetCatalog(bad);
        auto rz = r->ResizeTarget(0, 64);
        auto rr2 = r->Render(Camera{}, variants[0], {rt.Rtv.Get(), 63, 64});
        if (s.HasError() && rz.HasError() && rr2.HasError()) ++cpuFailsOk;
    }
    context->Flush();
    Check(cpuFailsOk == 50 && DeviceRefCount(device) == refBeforeCpuFailLoops
        && r->GetStatistics().CatalogStarCount == catStarsBefore,
        "50 CPU-validation failure loops keep state and device COM refcount stable with no latch");

    // Check D3D11 debug InfoQueue over clean render + simulated removal + CPU-validation failures.
    std::array<std::uint64_t, 5> sev{};
    ReadInfoQueueSeverities(infoQueue, sev);
    std::cout << "C25InfoQueueCleanLoopMessages corruption=" << sev[0] << " error=" << sev[1]
              << " warning=" << sev[2] << " info=" << sev[3] << " message=" << sev[4]
              << " infoQueueAvailable=" << (infoQueue != nullptr ? 1 : 0) << '\n';
    if (infoQueue != nullptr)
    {
        Check(sev[0] == 0 && sev[1] == 0,
            "ID3D11InfoQueue reports 0 CORRUPTION and 0 ERROR messages (Map/Unmap symmetry and valid state calls)");
    }

    // Real invalid D3D11 request on ResizeTarget AFTER clean readout to capture expected debug validation messages separately.
    if (infoQueue != nullptr) infoQueue->ClearStoredMessages();
    auto badRz = r->ResizeTarget((std::numeric_limits<std::uint32_t>::max)(), 64);
    context->Flush();
    std::array<std::uint64_t, 5> realSev{};
    ReadInfoQueueSeverities(infoQueue, realSev);
    std::cout << "C25RealInvalidApiMessages corruption=" << realSev[0] << " error=" << realSev[1]
              << " warning=" << realSev[2] << " (expected D3D11 debug validation errors for deliberately invalid API request)\n";
    Check(badRz.HasError() && badRz.Error().Code == ErrorCode::RenderInitializationFailed,
        "real invalid ResizeTarget(UINT32_MAX) after clean loops still fails cleanly with strong commit");
    if (infoQueue != nullptr) infoQueue->ClearStoredMessages();

    r.reset();
    context->Flush();
}
}

int main()
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    bool debugDevice = SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
        D3D11_CREATE_DEVICE_DEBUG, levels, 1, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf()));
    if (!debugDevice || device == nullptr || context == nullptr)
    {
        device.Reset();
        context.Reset();
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 1,
            D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf())))
        {
            std::cerr << "Fatal: could not create WARP device\n";
            return 1;
        }
    }

    ComPtr<ID3D11InfoQueue> infoQueue;
    if (debugDevice && device != nullptr)
    {
        device->QueryInterface(__uuidof(ID3D11InfoQueue), reinterpret_cast<void**>(infoQueue.GetAddressOf()));
    }

    ComPtr<ID3D11Device> otherDevice;
    ComPtr<ID3D11DeviceContext> otherContext;
    D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 1,
        D3D11_SDK_VERSION, otherDevice.GetAddressOf(), nullptr, otherContext.GetAddressOf());
    TargetFixture otherRt;
    TargetFixture rtMain;
    if (otherDevice != nullptr)
    {
        CreateTargetFixture(otherDevice.Get(), 64, 64, false, otherRt);
    }
    CreateTargetFixture(device.Get(), 64, 64, false, rtMain);

    // Clean InfoQueue sections first (allocation/steady-state and simulated removal and CPU-validation failure tests).
    TestSteadyStateAllocationAndRefcounts(device.Get(), context.Get(), infoQueue.Get());
    TestSimulatedRemovalAndRecreation(device.Get(), context.Get());
    TestStateRestorationAndHazard(device.Get(), context.Get(), otherDevice.Get(), otherRt, rtMain);

    // Real invalid D3D11 requests and Create/upload failure tests after clean InfoQueue assertions.
    TestCreateAndUploadFailures(device.Get(), context.Get(), otherDevice.Get(), otherContext.Get());
    TestPsfBothPaths(device.Get(), context.Get());

    otherRt.Rtv.Reset();
    otherRt.Texture.Reset();
    otherRt.Staging.Reset();
    otherContext.Reset();
    otherDevice.Reset();
    infoQueue.Reset();
    context.Reset();
    device.Reset();

    std::cout << "D3D11StateTests: checks=" << Checks << " failures=" << Failures
              << " debugDevice=" << (debugDevice ? 1 : 0)
              << " simulatedRemovalOnly=1 realGpuResetTriggered=0\n";
    return Failures == 0 ? 0 : 1;
}
