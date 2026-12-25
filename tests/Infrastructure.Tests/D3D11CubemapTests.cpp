#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderStatistics.h"
#include "TheStars/D3D11/RenderTarget.h"

#include "Core/Rendering/CoordinateTransform.h"
#include "Core/Rendering/StarProjection.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h"
#include "Infrastructure/Rendering/D3D11/D3D11TestSeam.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/StarRecord.h"

#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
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

static_assert(sizeof(TheStars::D3D11Renderer) == sizeof(void*));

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

Vector3 NormalizedVec(float x, float y, float z)
{
    return Vector3{x, y, z}.Normalized().value_or(Vector3{0.0F, 0.0F, 1.0F});
}

StarRecord MakeStar(std::uint64_t id, Vector3 dir, float mag, Color3 color = {1.0F, 1.0F, 1.0F})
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
    return Catalog(CatalogId{26, 26}, meta, stars);
}

RenderSettings LinearStarSettings(BloomMode mode = BloomMode::Classic)
{
    RenderSettings s{};
    s.Exposure = 0.0F;
    s.SizeMode = StarSizeMode::Legacy;
    s.LegacyPixelSigma = 1.5F;
    s.AngularSigma = 1.0F;
    s.Bloom = mode;
    s.BloomIntensity = 0.0F;
    s.BloomThreshold = 0.08F;
    s.Tonemapping = ToneMapping::Off;
    s.Output = OutputTransform::Linear;
    return s;
}

// Independent hardcoded expectation from source StarfieldNative.cpp GetCubemapFaceOrientation.
Camera ExpectedFaceCamera(std::size_t index)
{
    struct Basis
    {
        Vector3 R;
        Vector3 U;
        Vector3 F;
    };
    constexpr std::array<Basis, 6> bases = {{
        {Vector3{0.0F, 0.0F, -1.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{1.0F, 0.0F, 0.0F}},
        {Vector3{0.0F, 0.0F, 1.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{-1.0F, 0.0F, 0.0F}},
        {Vector3{-1.0F, 0.0F, 0.0F}, Vector3{0.0F, 0.0F, 1.0F}, Vector3{0.0F, 1.0F, 0.0F}},
        {Vector3{1.0F, 0.0F, 0.0F}, Vector3{0.0F, 0.0F, 1.0F}, Vector3{0.0F, -1.0F, 0.0F}},
        {Vector3{1.0F, 0.0F, 0.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{0.0F, 0.0F, 1.0F}},
        {Vector3{-1.0F, 0.0F, 0.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{0.0F, 0.0F, -1.0F}}
    }};
    Camera cam{};
    cam.Right = bases[index].R;
    cam.Up = bases[index].U;
    cam.Forward = bases[index].F;
    cam.VerticalFovRadians = std::numbers::pi_v<float> * 0.5F;
    return cam;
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

bool CreateTargetFixture(
    ID3D11Device* device, std::uint32_t w, std::uint32_t h, bool withSrv, TargetFixture& out)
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

    auto tex = D3D11ResourceFactory::CreateTexture2D(device, desc, nullptr, "cubetest.tex");
    if (tex.HasError()) return false;
    auto rtv = D3D11ResourceFactory::CreateRenderTargetView(device, tex.Value().Get(), nullptr, "cubetest.rtv");
    if (rtv.HasError()) return false;
    out.Texture = std::move(tex).Value();
    out.Rtv = std::move(rtv).Value();
    if (withSrv)
    {
        auto srv = D3D11ResourceFactory::CreateShaderResourceView(device, out.Texture.Get(), nullptr, "cubetest.srv");
        if (srv.HasError()) return false;
        out.Srv = std::move(srv).Value();
    }

    D3D11_TEXTURE2D_DESC sdesc = desc;
    sdesc.Usage = D3D11_USAGE_STAGING;
    sdesc.BindFlags = 0;
    sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    auto staging = D3D11ResourceFactory::CreateTexture2D(device, sdesc, nullptr, "cubetest.staging");
    if (staging.HasError()) return false;
    out.Staging = std::move(staging).Value();
    out.Width = w;
    out.Height = h;
    return true;
}

bool ReadViewportPixels(ID3D11DeviceContext* context, TargetFixture& rt, std::vector<float>& outPixels)
{
    outPixels.resize(static_cast<std::size_t>(rt.Width) * rt.Height * 4U);
    context->CopyResource(rt.Staging.Get(), rt.Texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(rt.Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)) || mapped.pData == nullptr)
    {
        return false;
    }
    const std::size_t rowBytes = static_cast<std::size_t>(rt.Width) * 4U * sizeof(float);
    for (std::uint32_t y = 0; y < rt.Height; ++y)
    {
        const auto* src = static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch;
        std::memcpy(outPixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(rt.Width) * 4U, src, rowBytes);
    }
    context->Unmap(rt.Staging.Get(), 0);
    return true;
}

struct Moments
{
    double Weight = 0.0;
    double MeanX = 0.0;
    double MeanY = 0.0;
    bool AlphaOpaque = true;
    bool AllFinite = true;
    std::uint64_t NonZeroPixels = 0;
};

Moments ComputeMoments(
    const std::vector<float>& px, std::uint32_t w, std::uint32_t h,
    std::uint32_t x0, std::uint32_t x1, std::uint32_t y0, std::uint32_t y1)
{
    Moments m{};
    const std::uint32_t xa = (x0 < w) ? x0 : w;
    const std::uint32_t xb = (x1 < w) ? x1 : w;
    const std::uint32_t ya = (y0 < h) ? y0 : h;
    const std::uint32_t yb = (y1 < h) ? y1 : h;
    for (std::uint32_t y = ya; y < yb; ++y)
    {
        for (std::uint32_t x = xa; x < xb; ++x)
        {
            const std::size_t idx = (static_cast<std::size_t>(y) * w + x) * 4U;
            const float r = px[idx];
            const float g = px[idx + 1];
            const float b = px[idx + 2];
            const float a = px[idx + 3];
            if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || !std::isfinite(a))
            {
                m.AllFinite = false;
            }
            if (a != 1.0F)
            {
                m.AlphaOpaque = false;
            }
            const double weight = static_cast<double>(r) + static_cast<double>(g) + static_cast<double>(b);
            if (weight > 1e-7)
            {
                ++m.NonZeroPixels;
            }
            if (weight > 0.0)
            {
                m.Weight += weight;
                m.MeanX += weight * (static_cast<double>(x) + 0.5);
                m.MeanY += weight * (static_cast<double>(y) + 0.5);
            }
        }
    }
    if (m.Weight > 0.0)
    {
        m.MeanX /= m.Weight;
        m.MeanY /= m.Weight;
    }
    return m;
}

std::uint64_t CountNonBackground(const ImagePixels& img)
{
    std::uint64_t count = 0;
    for (std::size_t i = 0; i < img.Pixels.size(); i += 4U)
    {
        if (img.Pixels[i] + img.Pixels[i + 1] + img.Pixels[i + 2] > 1e-6F)
        {
            ++count;
        }
    }
    return count;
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
    ComPtr<ID3D11Buffer> VsCb0;
    ComPtr<ID3D11Buffer> PsCb0;
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> VsSrvs;
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> PsSrvs;
    ComPtr<ID3D11SamplerState> PsSampler0;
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
        VsCb0.Reset();
        PsCb0.Reset();
        context->VSGetConstantBuffers(0, 1, VsCb0.ReleaseAndGetAddressOf());
        context->PSGetConstantBuffers(0, 1, PsCb0.ReleaseAndGetAddressOf());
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
        context->PSGetSamplers(0, 1, PsSampler0.ReleaseAndGetAddressOf());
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
    if (a.Dsv.Get() != b.Dsv.Get() || a.Blend.Get() != b.Blend.Get() || a.Depth.Get() != b.Depth.Get()) return false;
    if (a.Factor != b.Factor || a.Mask != b.Mask || a.StencilRef != b.StencilRef) return false;
    if (a.Raster.Get() != b.Raster.Get() || a.ViewportCount != b.ViewportCount || a.ScissorCount != b.ScissorCount) return false;
    for (UINT i = 0; i < a.ViewportCount && i < 16; ++i)
    {
        if (a.Viewports[i].TopLeftX != b.Viewports[i].TopLeftX
            || a.Viewports[i].TopLeftY != b.Viewports[i].TopLeftY
            || a.Viewports[i].Width != b.Viewports[i].Width
            || a.Viewports[i].Height != b.Viewports[i].Height
            || a.Viewports[i].MinDepth != b.Viewports[i].MinDepth
            || a.Viewports[i].MaxDepth != b.Viewports[i].MaxDepth) return false;
    }
    for (UINT i = 0; i < a.ScissorCount && i < 16; ++i)
    {
        if (std::memcmp(&a.Scissors[i], &b.Scissors[i], sizeof(D3D11_RECT)) != 0) return false;
    }
    if (a.Vs.Get() != b.Vs.Get() || a.Ps.Get() != b.Ps.Get()
        || a.VsCb0.Get() != b.VsCb0.Get() || a.PsCb0.Get() != b.PsCb0.Get()) return false;
    for (std::size_t i = 0; i < 16; ++i)
    {
        if (a.VsSrvs[i].Get() != b.VsSrvs[i].Get() || a.PsSrvs[i].Get() != b.PsSrvs[i].Get()) return false;
    }
    return a.PsSampler0.Get() == b.PsSampler0.Get()
        && a.Layout.Get() == b.Layout.Get()
        && a.Topology == b.Topology
        && a.Vb0.Get() == b.Vb0.Get()
        && a.VbStride == b.VbStride
        && a.VbOffset == b.VbOffset
        && a.Ib.Get() == b.Ib.Get()
        && a.IbFormat == b.IbFormat
        && a.IbOffset == b.IbOffset;
}

struct PoisonSet
{
    std::array<TargetFixture, 2> Rts;
    ComPtr<ID3D11Texture2D> DepthTex;
    ComPtr<ID3D11DepthStencilView> Dsv;
    ComPtr<ID3D11BlendState> Blend;
    ComPtr<ID3D11DepthStencilState> Depth;
    ComPtr<ID3D11RasterizerState> Raster;
    ComPtr<ID3D11Buffer> VsCb;
    ComPtr<ID3D11Buffer> PsCb;
    ComPtr<ID3D11SamplerState> Sampler;
    std::array<ComPtr<ID3D11Texture2D>, 2> Tex;
    std::array<ComPtr<ID3D11ShaderResourceView>, 2> Srv;
    ComPtr<ID3D11Buffer> Vb;
    ComPtr<ID3D11Buffer> Ib;

    bool Build(ID3D11Device* device)
    {
        if (!CreateTargetFixture(device, 64, 64, false, Rts[0])
            || !CreateTargetFixture(device, 64, 64, false, Rts[1])) return false;

        D3D11_TEXTURE2D_DESC dd{};
        dd.Width = 64;
        dd.Height = 64;
        dd.MipLevels = 1;
        dd.ArraySize = 1;
        dd.Format = DXGI_FORMAT_D32_FLOAT;
        dd.SampleDesc.Count = 1;
        dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(device->CreateTexture2D(&dd, nullptr, DepthTex.GetAddressOf()))
            || FAILED(device->CreateDepthStencilView(DepthTex.Get(), nullptr, Dsv.GetAddressOf()))) return false;

        D3D11_BLEND_DESC bd{};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(device->CreateBlendState(&bd, Blend.GetAddressOf()))) return false;

        D3D11_DEPTH_STENCIL_DESC dsd{};
        dsd.DepthEnable = FALSE;
        dsd.DepthFunc = D3D11_COMPARISON_NEVER;
        dsd.StencilEnable = TRUE;
        dsd.StencilReadMask = 0x0F;
        dsd.StencilWriteMask = 0x0F;
        dsd.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        dsd.FrontFace.StencilPassOp = D3D11_STENCIL_OP_REPLACE;
        dsd.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        dsd.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        dsd.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        dsd.BackFace.StencilPassOp = D3D11_STENCIL_OP_REPLACE;
        dsd.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        dsd.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        if (FAILED(device->CreateDepthStencilState(&dsd, Depth.GetAddressOf()))) return false;

        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_WIREFRAME;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE;
        if (FAILED(device->CreateRasterizerState(&rd, Raster.GetAddressOf()))) return false;

        D3D11_BUFFER_DESC bcd{};
        bcd.ByteWidth = 256;
        bcd.Usage = D3D11_USAGE_DEFAULT;
        bcd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(device->CreateBuffer(&bcd, nullptr, VsCb.GetAddressOf()))
            || FAILED(device->CreateBuffer(&bcd, nullptr, PsCb.GetAddressOf()))) return false;

        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR;
        sd.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
        sd.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(device->CreateSamplerState(&sd, Sampler.GetAddressOf()))) return false;

        for (std::size_t i = 0; i < 2; ++i)
        {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = 32;
            td.Height = 32;
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
            td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(device->CreateTexture2D(&td, nullptr, Tex[i].GetAddressOf()))
                || FAILED(device->CreateShaderResourceView(Tex[i].Get(), nullptr, Srv[i].GetAddressOf()))) return false;
        }

        D3D11_BUFFER_DESC vbd{};
        vbd.ByteWidth = 1024;
        vbd.Usage = D3D11_USAGE_DEFAULT;
        vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        if (FAILED(device->CreateBuffer(&vbd, nullptr, Vb.GetAddressOf()))) return false;
        vbd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        if (FAILED(device->CreateBuffer(&vbd, nullptr, Ib.GetAddressOf()))) return false;
        return true;
    }

    void Apply(ID3D11DeviceContext* context) const
    {
        ID3D11RenderTargetView* rtvs[8] = {
            Rts[0].Rtv.Get(), Rts[1].Rtv.Get(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
        context->OMSetRenderTargets(8, rtvs, Dsv.Get());
        const float factor[4] = {0.2F, 0.3F, 0.4F, 0.5F};
        context->OMSetBlendState(Blend.Get(), factor, 0x0F0F0F0FU);
        context->OMSetDepthStencilState(Depth.Get(), 11);
        context->RSSetState(Raster.Get());
        const D3D11_VIEWPORT vps[2] = {
            {10.0F, 12.0F, 100.0F, 80.0F, 0.25F, 0.75F},
            {3.0F, 5.0F, 32.0F, 40.0F, 0.0F, 1.0F}};
        context->RSSetViewports(2, vps);
        context->VSSetShader(nullptr, nullptr, 0);
        context->PSSetShader(nullptr, nullptr, 0);
        ID3D11Buffer* vsCb = VsCb.Get();
        context->VSSetConstantBuffers(0, 1, &vsCb);
        ID3D11Buffer* psCb = PsCb.Get();
        context->PSSetConstantBuffers(0, 1, &psCb);
        ID3D11ShaderResourceView* vsSrvs[16];
        ID3D11ShaderResourceView* psSrvs[16];
        for (std::size_t i = 0; i < 16; ++i)
        {
            vsSrvs[i] = Srv[i % 2].Get();
            psSrvs[i] = Srv[(i + 1) % 2].Get();
        }
        context->VSSetShaderResources(0, 16, vsSrvs);
        context->PSSetShaderResources(0, 16, psSrvs);
        ID3D11SamplerState* sampler = Sampler.Get();
        context->PSSetSamplers(0, 1, &sampler);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        ID3D11Buffer* vb = Vb.Get();
        const UINT stride = 20;
        const UINT offset = 8;
        context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        context->IASetIndexBuffer(Ib.Get(), DXGI_FORMAT_R32_UINT, 4);
    }
};

std::uint32_t DeviceRefCount(ID3D11Device* device)
{
    const ULONG afterAdd = device->AddRef();
    device->Release();
    return afterAdd - 1U;
}

void PrintInfoQueueCounts(ID3D11InfoQueue* infoQueue, const char* label)
{
    std::uint64_t counts[5] = {};
    if (infoQueue == nullptr)
    {
        std::cout << label << " infoQueueAvailable=0\n";
        return;
    }
    const UINT64 total = infoQueue->GetNumStoredMessages();
    for (UINT64 i = 0; i < total; ++i)
    {
        SIZE_T byteLength = 0;
        if (SUCCEEDED(infoQueue->GetMessage(i, nullptr, &byteLength)) && byteLength >= sizeof(D3D11_MESSAGE))
        {
            std::vector<std::uint8_t> buffer(byteLength);
            auto* msg = reinterpret_cast<D3D11_MESSAGE*>(buffer.data());
            if (SUCCEEDED(infoQueue->GetMessage(i, msg, &byteLength)))
            {
                const int sev = static_cast<int>(msg->Severity);
                if (sev >= 0 && sev < 5) ++counts[sev];
            }
        }
    }
    std::cout << label << " corruption=" << counts[0] << " error=" << counts[1]
              << " warning=" << counts[2] << " info=" << counts[3] << " message=" << counts[4]
              << " total=" << total << " infoQueueAvailable=1\n";
}

std::uint64_t InfoQueueSeverityCount(ID3D11InfoQueue* infoQueue, D3D11_MESSAGE_SEVERITY sev)
{
    if (infoQueue == nullptr) return 0;
    std::uint64_t count = 0;
    const UINT64 total = infoQueue->GetNumStoredMessages();
    for (UINT64 i = 0; i < total; ++i)
    {
        SIZE_T byteLength = 0;
        if (SUCCEEDED(infoQueue->GetMessage(i, nullptr, &byteLength)) && byteLength >= sizeof(D3D11_MESSAGE))
        {
            std::vector<std::uint8_t> buffer(byteLength);
            auto* msg = reinterpret_cast<D3D11_MESSAGE*>(buffer.data());
            if (SUCCEEDED(infoQueue->GetMessage(i, msg, &byteLength)) && msg->Severity == sev)
            {
                ++count;
            }
        }
    }
    return count;
}

void TestTypeContracts()
{
    Check(static_cast<std::uint32_t>(CubemapFace::PositiveX) == 0U, "CubemapFace PositiveX == 0");
    Check(static_cast<std::uint32_t>(CubemapFace::NegativeX) == 1U, "CubemapFace NegativeX == 1");
    Check(static_cast<std::uint32_t>(CubemapFace::PositiveY) == 2U, "CubemapFace PositiveY == 2");
    Check(static_cast<std::uint32_t>(CubemapFace::NegativeY) == 3U, "CubemapFace NegativeY == 3");
    Check(static_cast<std::uint32_t>(CubemapFace::PositiveZ) == 4U, "CubemapFace PositiveZ == 4");
    Check(static_cast<std::uint32_t>(CubemapFace::NegativeZ) == 5U, "CubemapFace NegativeZ == 5");
    Check(sizeof(CubemapFace) == sizeof(std::uint32_t), "CubemapFace underlying width uint32_t");

    ImagePixels empty{};
    Check(!empty.IsValid() && empty.Width == 0U && empty.Height == 0U && empty.Pixels.empty(),
          "default ImagePixels invalid and empty");
    ImagePixels sized{4U, 2U, std::vector<float>(32U, 0.0F)};
    Check(sized.IsValid(), "sized ImagePixels IsValid");
    ImagePixels same{4U, 2U, std::vector<float>(32U, 0.0F)};
    Check(sized == same, "ImagePixels equality operator works");
    sized.Pixels[5] = 0.25F;
    Check(!(sized == same), "ImagePixels inequality on pixel change works");
    ImagePixels wrongSize{4U, 2U, std::vector<float>(30U, 0.0F)};
    Check(!wrongSize.IsValid(), "ImagePixels wrong buffer size rejected by IsValid");
}

void TestBasisOrientationAndAllSizes(ID3D11Device* device, ID3D11DeviceContext* context)
{
    for (std::size_t f = 0; f < 6; ++f)
    {
        const Camera cam = ExpectedFaceCamera(f);
        Check(cam.IsOrthonormal(1e-6F), "expected face basis orthonormal right-handed");

        // Place stars off-center along +Right and +Up relative to expected basis; centers land at known pixels.
        const Vector3 dirCenter = cam.Forward;
        const Vector3 dirRightUp = (cam.Forward + cam.Right * 0.35F + cam.Up * 0.25F).Normalized().value_or(cam.Forward);
        const Vector3 dirLeftDown = (cam.Forward - cam.Right * 0.45F - cam.Up * 0.3F).Normalized().value_or(cam.Forward);
        const std::vector<StarRecord> stars = {
            MakeStar(1, dirCenter, -3.0F, {1.0F, 0.8F, 0.6F}),
            MakeStar(2, dirRightUp, -3.0F, {1.0F, 0.8F, 0.6F}),
            MakeStar(3, dirLeftDown, -3.0F, {1.0F, 0.8F, 0.6F})
        };
        auto rendererRes = D3D11Renderer::Create(device, context);
        Check(rendererRes.HasValue(), "Create orientation renderer");
        if (!rendererRes.HasValue()) continue;
        auto renderer = std::move(rendererRes).Value();
        renderer->ResizeTarget(300, 180);

        auto sc = renderer->SetCatalog(MakeCatalog(stars));
        Check(sc.HasValue(), "SetCatalog orientation stars");

        const RenderSettings settings = LinearStarSettings(BloomMode::Classic);
        auto faceRes = renderer->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, settings);
        Check(faceRes.HasValue(), "RenderCubemapFace orientation succeeds");
        if (!faceRes.HasValue()) continue;
        const ImagePixels& img = faceRes.Value();
        Check(img.Width == 256U && img.Height == 256U && img.IsValid(), "orientation image dimensions and size valid");

        const RenderSettings& projSettings = settings;
        const StarProjectionResult pc = ProjectStar(dirCenter, cam, projSettings, 256, 256);
        const StarProjectionResult pr = ProjectStar(dirRightUp, cam, projSettings, 256, 256);
        const StarProjectionResult pl = ProjectStar(dirLeftDown, cam, projSettings, 256, 256);

        const Moments mc = ComputeMoments(img.Pixels, 256, 256, 100, 156, 100, 156);
        const Moments mr = ComputeMoments(img.Pixels, 256, 256,
            static_cast<std::uint32_t>(pr.CenterXPixels - 24.0F), static_cast<std::uint32_t>(pr.CenterXPixels + 24.0F),
            static_cast<std::uint32_t>(pr.CenterYPixels - 24.0F), static_cast<std::uint32_t>(pr.CenterYPixels + 24.0F));
        const Moments ml = ComputeMoments(img.Pixels, 256, 256,
            static_cast<std::uint32_t>(pl.CenterXPixels - 24.0F), static_cast<std::uint32_t>(pl.CenterXPixels + 24.0F),
            static_cast<std::uint32_t>(pl.CenterYPixels - 24.0F), static_cast<std::uint32_t>(pl.CenterYPixels + 24.0F));

        Check(mc.Weight > 0.0 && mr.Weight > 0.0 && ml.Weight > 0.0, "three expected face stars all visible on intended face");
        CheckNear(mc.MeanX, pc.CenterXPixels, 2.0, "center star centroid X matches ProjectStar");
        CheckNear(mc.MeanY, pc.CenterYPixels, 2.0, "center star centroid Y matches ProjectStar");
        CheckNear(mr.MeanX, pr.CenterXPixels, 2.0, "+Right/+Up star centroid X (larger column = +Right)");
        CheckNear(mr.MeanY, pr.CenterYPixels, 2.0, "+Right/+Up star centroid Y (smaller row = +Up top-left)");
        Check(mr.MeanY < mc.MeanY, "top-left convention: +Up star appears above center (smaller row index)");
        Check(ml.MeanX < mc.MeanX && ml.MeanY > mc.MeanY, "top-left convention: -Right/-Up star appears left and below center");
        Check(mc.AllFinite && mc.AlphaOpaque && mr.AlphaOpaque && ml.AlphaOpaque,
              "orientation pixels finite and alpha exactly 1.0");

        // Verify render settings presentation options apply (SoftHdr and sRGB/ACES path produce non-zero finite output).
        RenderSettings softSettings{};
        auto softFace = renderer->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, softSettings);
        Check(softFace.HasValue() && softFace.Value().IsValid(), "default SoftHdr ACES sRGB RenderCubemapFace succeeds");
        if (softFace.HasValue())
        {
            Check(CountNonBackground(softFace.Value()) > 0U, "default SoftHdr face has non-background pixels");
            Check(ComputeMoments(softFace.Value().Pixels, 256, 256, 0, 256, 0, 256).AlphaOpaque,
                  "default SoftHdr face alpha exactly 1.0");
        }

        // Also render a square 256x256 viewport target with Render to prove face Render matches viewport Render path.
        TargetFixture squareRt{};
        Check(CreateTargetFixture(device, 256, 256, false, squareRt), "square viewport fixture created");
        Check(renderer->ResizeTarget(256, 256).HasValue(), "ResizeTarget 256 square for viewport parity");
        const float zeroBg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        context->ClearRenderTargetView(squareRt.Rtv.Get(), zeroBg);
        Check(renderer->Render(cam, settings, RenderTarget{squareRt.Rtv.Get(), 256, 256}).HasValue(),
              "viewport Render with same face camera succeeds");
        std::vector<float> vpPx;
        Check(ReadViewportPixels(context, squareRt, vpPx), "square viewport readback");
        Check(vpPx.size() == img.Pixels.size(), "viewport and cubemap pixel vector sizes match");
        if (vpPx.size() == img.Pixels.size())
        {
            double maxDiff = 0.0;
            for (std::size_t i = 0; i < vpPx.size(); ++i)
            {
                if (i % 4U == 3U) continue;
                maxDiff = (std::max)(maxDiff, static_cast<double>(std::fabs(vpPx[i] - img.Pixels[i])));
            }
            Check(maxDiff == 0.0, "cubemap face RGB bit-identical to viewport Render on black background");
        }
    }

    // All five approved export sizes on one face, including non-square prior viewport geometry preservation.
    auto rRes = D3D11Renderer::Create(device, context);
    Check(rRes.HasValue(), "Create size-sweep renderer");
    if (!rRes.HasValue()) return;
    auto r = std::move(rRes).Value();
    Check(r->SetCatalog(MakeCatalog({MakeStar(10, Vector3{0.0F, 0.0F, 1.0F}, -3.0F)})).HasValue(), "size sweep SetCatalog");
    Check(r->ResizeTarget(333, 222).HasValue(), "size sweep initial viewport 333x222");
    const RenderSettings settings = LinearStarSettings();
    for (std::uint32_t size : {256U, 512U, 1024U, 2048U, 4096U})
    {
        const RenderStatistics beforeStats = r->GetStatistics();
        auto face = r->RenderCubemapFace(CubemapFace::PositiveZ, size, settings);
        Check(face.HasValue(), "approved face size accepted");
        if (!face.HasValue()) continue;
        Check(face.Value().Width == size && face.Value().Height == size && face.Value().IsValid(),
              "approved face size exact dimensions and valid buffer");
        const Moments m = ComputeMoments(face.Value().Pixels, size, size,
            size / 2U - 64U, size / 2U + 64U, size / 2U - 64U, size / 2U + 64U);
        Check(m.Weight > 0.0 && m.AllFinite && m.AlphaOpaque, "size-sweep center star visible, finite, alpha 1");
        CheckNear(m.MeanX, static_cast<double>(size) * 0.5, static_cast<double>(size) * 0.01 + 1.0,
                  "size-sweep center star X near center");
        Check(r->GetStatistics() == beforeStats, "size-sweep preserves GetStatistics exactly");

        TargetFixture vp{};
        Check(CreateTargetFixture(device, 333, 222, false, vp), "size-sweep viewport RT 333x222");
        const float zeroBg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        context->ClearRenderTargetView(vp.Rtv.Get(), zeroBg);
        Check(r->Render(Camera{}, settings, RenderTarget{vp.Rtv.Get(), 333, 222}).HasValue(),
              "viewport geometry 333x222 still recorded after face export");
        std::cout << "C26FaceSize size=" << size << " nonBackgroundPx=" << CountNonBackground(face.Value()) << '\n';
    }
}

Vector3 RotateAxisX(const Vector3& v, float deg)
{
    const float rad = deg * (std::numbers::pi_v<float> / 180.0F);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    return Vector3{v.X, v.Y * c - v.Z * s, v.Y * s + v.Z * c};
}

Vector3 RotateAxisY(const Vector3& v, float deg)
{
    const float rad = deg * (std::numbers::pi_v<float> / 180.0F);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    return Vector3{v.X * c + v.Z * s, v.Y, -v.X * s + v.Z * c};
}

Vector3 RotateAxisZ(const Vector3& v, float deg)
{
    const float rad = deg * (std::numbers::pi_v<float> / 180.0F);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    return Vector3{v.X * c - v.Y * s, v.X * s + v.Y * c, v.Z};
}

void TestCatalogRotationApplies(ID3D11Device* device, ID3D11DeviceContext* context)
{
    const EulerDegrees rot{35.0F, 310.0F, 120.0F};
    const Camera cam = ExpectedFaceCamera(0);
    const Vector3 targetOnFace = (cam.Forward + cam.Right * 0.2F + cam.Up * 0.15F).Normalized().value_or(cam.Forward);
    const Vector3 step1 = RotateAxisZ(targetOnFace, -rot.Z);
    const Vector3 step2 = RotateAxisY(step1, -rot.Y);
    const Vector3 baseDir = RotateAxisX(step2, -rot.X).Normalized().value_or(step2);
    const Vector3 rotated = RotateDirection(baseDir, rot);
    auto rRes = D3D11Renderer::Create(device, context);
    Check(rRes.HasValue(), "Create rotation renderer");
    if (!rRes.HasValue()) return;
    auto r = std::move(rRes).Value();
    Check(r->SetCatalog(MakeCatalog({MakeStar(42, baseDir, -3.0F)}, rot)).HasValue(), "rotation SetCatalog");
    const RenderSettings settings = LinearStarSettings();
    const CubemapFace face = CubemapFace::PositiveX;
    CheckNear(rotated.Dot(targetOnFace), 1.0, 1e-4, "inverse-rotated base direction recovers target direction");
    auto img = r->RenderCubemapFace(face, 256U, settings);
    Check(img.HasValue(), "rotation RenderCubemapFace succeeds");
    if (!img.HasValue()) return;
    const StarProjectionResult p = ProjectStar(rotated, cam, settings, 256, 256);
    Check(p.IsVisible, "rotated direction projected onto +X face");
    const Moments m = ComputeMoments(img.Value().Pixels, 256, 256,
        static_cast<std::uint32_t>(p.CenterXPixels - 24.0F), static_cast<std::uint32_t>(p.CenterXPixels + 24.0F),
        static_cast<std::uint32_t>(p.CenterYPixels - 24.0F), static_cast<std::uint32_t>(p.CenterYPixels + 24.0F));
    CheckNear(m.MeanX, p.CenterXPixels, 2.0, "catalog rotation X then Y then Z applied to face star X");
    CheckNear(m.MeanY, p.CenterYPixels, 2.0, "catalog rotation X then Y then Z applied to face star Y");
}

void TestSeamContinuity(ID3D11Device* device, ID3D11DeviceContext* context)
{
    const RenderSettings settings = LinearStarSettings();

    // 12 shared edges: pairs of adjacent (non-opposite) face normals; place one star at each edge midpoint.
    const Camera cams[6] = {
        ExpectedFaceCamera(0), ExpectedFaceCamera(1), ExpectedFaceCamera(2),
        ExpectedFaceCamera(3), ExpectedFaceCamera(4), ExpectedFaceCamera(5)};

    std::vector<StarRecord> edgeStars;
    struct EdgeCase
    {
        int FaceA;
        int FaceB;
        Vector3 Dir;
        float ProjectedPosA;
        float ProjectedPosB;
        bool VerticalA;
        bool HighCoordA;
        bool VerticalB;
    };
    std::vector<EdgeCase> edges;
    for (int a = 0; a < 6; ++a)
    {
        for (int b = a + 1; b < 6; ++b)
        {
            if (std::fabs(cams[a].Forward.Dot(cams[b].Forward)) > 0.5F) continue;
            const Vector3 dir = (cams[a].Forward + cams[b].Forward).Normalized().value_or(cams[a].Forward);
            const StarProjectionResult pa = ProjectStar(dir, cams[a], settings, 256, 256);
            const StarProjectionResult pb = ProjectStar(dir, cams[b], settings, 256, 256);
            Check(pa.IsVisible && pb.IsVisible, "shared-edge midpoint projects onto both adjacent faces");
            EdgeCase ec{};
            ec.FaceA = a;
            ec.FaceB = b;
            ec.Dir = dir;
            const bool onX = std::fabs(pa.CenterXPixels) < 0.05F || std::fabs(pa.CenterXPixels - 256.0F) < 0.05F;
            ec.VerticalA = onX; // border is a fixed X column when center lies at X=0 or X=256
            ec.ProjectedPosA = onX ? pa.CenterXPixels : pa.CenterYPixels;
            if (onX)
            {
                ec.HighCoordA = pa.CenterXPixels > 128.0F;
                const bool bVertical = std::fabs(pb.CenterXPixels) < 0.05F || std::fabs(pb.CenterXPixels - 256.0F) < 0.05F;
                ec.VerticalB = bVertical;
                ec.ProjectedPosB = bVertical ? pb.CenterXPixels : pb.CenterYPixels;
            }
            else
            {
                ec.HighCoordA = pa.CenterYPixels > 128.0F;
                const bool bVertical = std::fabs(pb.CenterXPixels) < 0.05F || std::fabs(pb.CenterXPixels - 256.0F) < 0.05F;
                ec.VerticalB = bVertical;
                ec.ProjectedPosB = bVertical ? pb.CenterXPixels : pb.CenterYPixels;
            }
            edgeStars.push_back(MakeStar(static_cast<std::uint64_t>(edges.size()) + 100U, dir, -3.0F));
            edges.push_back(ec);
        }
    }
    Check(edges.size() == 12U && edgeStars.size() == 12U, "cube has exactly 12 shared edges");

    auto rRes = D3D11Renderer::Create(device, context);
    Check(rRes.HasValue(), "Create seam renderer");
    if (!rRes.HasValue()) return;
    auto r = std::move(rRes).Value();
    Check(r->SetCatalog(MakeCatalog(edgeStars)).HasValue(), "seam SetCatalog 12 edge stars");

    ImagePixels faces[6];
    for (int f = 0; f < 6; ++f)
    {
        auto res = r->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, settings);
        Check(res.HasValue(), "seam RenderCubemapFace succeeds");
        if (res.HasValue()) faces[f] = std::move(res).Value();
    }

    // Border-pixel seam symmetry: star on seam gives equal Gaussian distance at symmetric pixel centers on both sides.
    double globalWorstRelDiff = 0.0;
    for (std::size_t e = 0; e < edges.size(); ++e)
    {
        const EdgeCase& ec = edges[e];
        // Locate star center along-edge coordinate via ProjectStar on A and B (non-border coordinate).
        const StarProjectionResult pa = ProjectStar(ec.Dir, cams[ec.FaceA], settings, 256, 256);
        const StarProjectionResult pb = ProjectStar(ec.Dir, cams[ec.FaceB], settings, 256, 256);
        const int lineA = (pa.CenterXPixels < 128.0F) ? 0 : 255;
        const int alongCenterA = static_cast<int>(std::lround(ec.VerticalA ? pa.CenterYPixels : pa.CenterXPixels));
        const int lineB = (ec.VerticalB ? (pb.CenterXPixels < 128.0F ? 0 : 255) : (pb.CenterYPixels < 128.0F ? 0 : 255));
        const int alongCenterB = static_cast<int>(std::lround(ec.VerticalB ? pb.CenterYPixels : pb.CenterXPixels));

        auto sampleLine = [](const ImagePixels& im, bool verticalLine, int fixedLine, int along) -> double
        {
            const int ca = std::clamp(along, 0, 255);
            const int x = verticalLine ? fixedLine : ca;
            const int y = verticalLine ? ca : fixedLine;
            const std::size_t i = (static_cast<std::size_t>(y) * 256U + static_cast<std::size_t>(x)) * 4U;
            return static_cast<double>(im.Pixels[i] + im.Pixels[i + 1] + im.Pixels[i + 2]);
        };

        double bestMeanAbs = std::numeric_limits<double>::max();
        double bestPeak = 0.0;
        for (int flip = 0; flip < 2; ++flip)
        {
            for (int shift = -2; shift <= 2; ++shift)
            {
                double sumAbs = 0.0;
                double peak = 0.0;
                for (int k = -20; k <= 20; ++k)
                {
                    const double va = sampleLine(faces[ec.FaceA], ec.VerticalA, lineA, alongCenterA + k);
                    const int bPos = flip ? (alongCenterB - k + shift) : (alongCenterB + k + shift);
                    const double vb = sampleLine(faces[ec.FaceB], ec.VerticalB, lineB, bPos);
                    sumAbs += std::fabs(va - vb);
                    peak = (std::max)(peak, (std::max)(va, vb));
                }
                const double meanAbs = sumAbs / 41.0;
                if (meanAbs < bestMeanAbs)
                {
                    bestMeanAbs = meanAbs;
                    bestPeak = peak;
                }
            }
        }
        Check(bestPeak > 0.01, "seam star produces non-background border signal on both adjacent faces");
        const double rel = bestPeak > 0.0 ? (bestMeanAbs / bestPeak) : 1.0;
        globalWorstRelDiff = (std::max)(globalWorstRelDiff, rel);
        Check(rel < 0.03, "shared-edge border profiles match continuously within 3% of peak");
    }
    std::cout << "C26SeamEdges count=" << edges.size() << " worstProfileRelDiff=" << globalWorstRelDiff << '\n';

    // Total cubemap flux conservation for a star exactly on a shared seam vs at +Z center (no dropped/duplicated flux).
    auto r2Res = D3D11Renderer::Create(device, context);
    Check(r2Res.HasValue(), "Create flux seam renderer");
    if (!r2Res.HasValue()) return;
    auto r2 = std::move(r2Res).Value();

    const Vector3 seamDir = NormalizedVec(1.0F, 0.0F, 1.0F); // exact +Z / +X shared edge midpoint
    Check(r2->SetCatalog(MakeCatalog({MakeStar(1, seamDir, -3.0F)})).HasValue(), "flux seam star SetCatalog");
    double seamEnergy[6] = {};
    double totalSeamEnergy = 0.0;
    for (int f = 0; f < 6; ++f)
    {
        auto res = r2->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, settings);
        Check(res.HasValue(), "flux seam face render succeeds");
        if (!res.HasValue()) return;
        seamEnergy[f] = ComputeMoments(res.Value().Pixels, 256, 256, 0, 256, 0, 256).Weight;
        totalSeamEnergy += seamEnergy[f];
    }

    Check(r2->SetCatalog(MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, -3.0F)})).HasValue(), "flux center star SetCatalog");
    auto centerFace = r2->RenderCubemapFace(CubemapFace::PositiveZ, 256U, settings);
    Check(centerFace.HasValue(), "flux center PZ render succeeds");
    double centerEnergy = centerFace.HasValue()
        ? ComputeMoments(centerFace.Value().Pixels, 256, 256, 0, 256, 0, 256).Weight : 0.0;
    // Other 5 faces contribute zero for star at +Z center (outside 3.5-sigma margin).
    double otherFacesEnergy = 0.0;
    for (int f = 0; f < 6; ++f)
    {
        if (f == 4) continue;
        auto res = r2->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, settings);
        if (res.HasValue())
        {
            otherFacesEnergy += ComputeMoments(res.Value().Pixels, 256, 256, 0, 256, 0, 256).Weight;
        }
    }
    const double ratio = centerEnergy > 0.0 ? (totalSeamEnergy / centerEnergy) : 0.0;
    // +X is face index 0, +Z is face index 4.
    const double halfShareA = centerEnergy > 0.0 ? (seamEnergy[0] / centerEnergy) : 0.0;
    const double halfShareB = centerEnergy > 0.0 ? (seamEnergy[4] / centerEnergy) : 0.0;
    Check(centerEnergy > 0.0 && otherFacesEnergy < centerEnergy * 1e-4, "center star energy isolated to PZ face");
    Check(ratio > 0.97 && ratio < 1.03, "seam star total energy across all 6 faces conserved (~1.0)");
    Check(halfShareA > 0.4 && halfShareA < 0.6 && halfShareB > 0.4 && halfShareB < 0.6,
          "seam star splits ~50/50 between two adjacent faces");
    std::cout << "C26SeamFlux centerEnergy=" << centerEnergy << " seamEnergySum=" << totalSeamEnergy
              << " ratio=" << ratio << " halfPX=" << halfShareA << " halfPZ=" << halfShareB << '\n';

    // Interior ownership: star near seam on one side has its center inside exactly one face interior.
    const Vector3 justInsideP = (Vector3{0.98F, 0.0F, 1.0F}).Normalized().value_or(Vector3{0.0F, 0.0F, 1.0F});
    int owningCount = 0;
    for (int f = 0; f < 6; ++f)
    {
        const auto p = ProjectStar(justInsideP, cams[f], settings, 256, 256);
        if (p.IsVisible && p.CenterXPixels > 1.0F && p.CenterXPixels < 255.0F
            && p.CenterYPixels > 1.0F && p.CenterYPixels < 255.0F) ++owningCount;
    }
    Check(owningCount == 1, "near-seam direction has exactly one owning face interior center");
}

void TestPreservationDeterminismAndAllocation(
    ID3D11Device* device, ID3D11DeviceContext* context, ID3D11InfoQueue* infoQueue)
{
    auto rRes = D3D11Renderer::Create(device, context);
    Check(rRes.HasValue(), "Create preservation renderer");
    if (!rRes.HasValue()) return;
    auto r = std::move(rRes).Value();

    Check(r->SetCatalog(MakeCatalog({MakeStar(1, NormalizedVec(0.1F, 0.2F, 1.0F), -3.0F), MakeStar(2, NormalizedVec(-0.3F, 0.1F, 1.0F), -2.5F)})).HasValue(),
          "preservation SetCatalog");
    Check(r->ResizeTarget(320, 200).HasValue(), "preservation ResizeTarget 320x200");

    Camera vpCam{};
    const RenderSettings vpSettings = LinearStarSettings(BloomMode::SoftHdr);
    TargetFixture vp{};
    Check(CreateTargetFixture(device, 320, 200, false, vp), "preservation viewport target");

    const float bg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    context->ClearRenderTargetView(vp.Rtv.Get(), bg);
    Check(r->Render(vpCam, vpSettings, RenderTarget{vp.Rtv.Get(), 320, 200}).HasValue(), "reference viewport Render");
    std::vector<float> refPx;
    Check(ReadViewportPixels(context, vp, refPx), "reference viewport pixels readback");
    const RenderStatistics refStats = r->GetStatistics();

    PoisonSet poison{};
    Check(poison.Build(device), "poison set built");
    poison.Apply(context);
    StateSnapshot beforeState;
    beforeState.Capture(context);

    if (infoQueue != nullptr) infoQueue->ClearStoredMessages();

    for (BloomMode mode : {BloomMode::Classic, BloomMode::SoftHdr})
    {
        RenderSettings s = vpSettings;
        s.Bloom = mode;
        for (int f = 0; f < 6; ++f)
        {
            auto first = r->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, s);
            auto second = r->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, s);
            Check(first.HasValue() && second.HasValue(), "preservation face render success Classic/Soft");
            if (first.HasValue() && second.HasValue())
            {
                Check(first.Value() == second.Value(), "repeated face export bit-identical determinism");
            }
            StateSnapshot afterState;
            afterState.Capture(context);
            Check(StatesMatch(beforeState, afterState), "caller D3D11 state restored after face export");
            Check(r->GetStatistics() == refStats, "GetStatistics bit-preserved after face export");
        }
    }

    // Re-render viewport into cleared target; geometry and catalog must be unchanged bit-for-bit.
    context->ClearRenderTargetView(vp.Rtv.Get(), bg);
    Check(r->Render(vpCam, vpSettings, RenderTarget{vp.Rtv.Get(), 320, 200}).HasValue(), "viewport Render after exports");
    std::vector<float> afterPx;
    Check(ReadViewportPixels(context, vp, afterPx), "viewport pixels after exports readback");
    Check(afterPx == refPx, "viewport Render after exports bit-identical to reference");

    // Steady-state Render remains zero-heap-allocation after face exports.
    TCountAllocations = true;
    TAllocationCount = 0;
    const std::uint64_t seqBefore = r->GetStatistics().FrameSequence;
    bool steadyOk = true;
    for (int i = 0; i < 200; ++i)
    {
        if (!r->Render(vpCam, vpSettings, RenderTarget{vp.Rtv.Get(), 320, 200}).HasValue()) steadyOk = false;
    }
    const std::size_t allocs = TAllocationCount;
    TCountAllocations = false;
    Check(steadyOk && allocs == 0U, "steady-state viewport Render has zero heap allocations after exports");
    Check(r->GetStatistics().FrameSequence == seqBefore + 200U, "FrameSequence advances by 200 in steady-state loop");

    // Reset caller poison state to avoid InfoQueue noise on OM RTV SRV hazards later? Keep poison (valid, non-conflicting).
    poison.Apply(context);

    // Device COM refcount stability across repeated face exports (after one warmup).
    context->Flush();
    const std::uint32_t baseRef = DeviceRefCount(device);
    for (int i = 0; i < 20; ++i)
    {
        auto res = r->RenderCubemapFace(static_cast<CubemapFace>(i % 6), (i % 2 == 0) ? 256U : 512U, vpSettings);
        if (!res.HasValue()) ++Failures;
    }
    context->Flush();
    const std::uint32_t afterRef = DeviceRefCount(device);
    Check(afterRef == baseRef, "device COM refcount stable across 20 repeated face exports");
    std::cout << "C26ExportRefCounts base=" << baseRef << " after=" << afterRef << '\n';

    PrintInfoQueueCounts(infoQueue, "C26CleanExportsInfoQueue");
    Check(InfoQueueSeverityCount(infoQueue, D3D11_MESSAGE_SEVERITY_CORRUPTION) == 0U
          && InfoQueueSeverityCount(infoQueue, D3D11_MESSAGE_SEVERITY_ERROR) == 0U,
          "InfoQueue corruption/error count is 0 across clean exports and steady-state renders");
    if (infoQueue != nullptr) infoQueue->ClearStoredMessages();
}

void TestFailuresAndRemoval(ID3D11Device* device, ID3D11DeviceContext* context)
{
    const RenderSettings settings = LinearStarSettings();
    std::cout << "deviceRemovalMode=SIMULATED_PER_INSTANCE_SEAM_NO_REAL_GPU_RESET\n";
    std::cout << "realD3D11Faults=CPU_VALIDATION_AND_INVALID_FACE_SIZE_NO_GPU_RESET\n";

    auto rRes = D3D11Renderer::Create(device, context);
    Check(rRes.HasValue(), "Create failure-test renderer");
    if (!rRes.HasValue()) return;
    auto r = std::move(rRes).Value();
    Check(r->SetCatalog(MakeCatalog({MakeStar(7, Vector3{0.0F, 0.0F, 1.0F}, -3.0F)})).HasValue(), "failure SetCatalog");
    Check(r->ResizeTarget(256, 128).HasValue(), "failure ResizeTarget 256x128");

    PoisonSet poison{};
    Check(poison.Build(device), "failure poison Build");
    poison.Apply(context);
    StateSnapshot beforeState;
    beforeState.Capture(context);
    const RenderStatistics statsBefore = r->GetStatistics();

    struct InvalidCase
    {
        const char* Label;
        CubemapFace Face;
        std::uint32_t Size;
        RenderSettings Settings;
        ErrorCode ExpectedCode;
        const char* ExpectedField;
    };
    RenderSettings badBloom = settings;
    badBloom.Bloom = static_cast<BloomMode>(99);
    RenderSettings badExposure = settings;
    badExposure.Exposure = std::numeric_limits<float>::quiet_NaN();

    const std::vector<InvalidCase> cases = {
        {"invalid face 6", static_cast<CubemapFace>(6), 256U, settings, ErrorCode::InvalidInput, "face"},
        {"invalid face 0xFFFFFFFF", static_cast<CubemapFace>(0xFFFFFFFFU), 256U, settings, ErrorCode::InvalidInput, "face"},
        {"size 0", CubemapFace::PositiveX, 0U, settings, ErrorCode::InvalidInput, "faceSize"},
        {"size 128", CubemapFace::PositiveX, 128U, settings, ErrorCode::InvalidInput, "faceSize"},
        {"size 300", CubemapFace::PositiveX, 300U, settings, ErrorCode::InvalidInput, "faceSize"},
        {"size 1000", CubemapFace::PositiveX, 1000U, settings, ErrorCode::InvalidInput, "faceSize"},
        {"size 8192", CubemapFace::PositiveX, 8192U, settings, ErrorCode::InvalidInput, "faceSize"},
        {"size UINT32_MAX", CubemapFace::PositiveX, std::numeric_limits<std::uint32_t>::max(), settings, ErrorCode::InvalidInput, "faceSize"},
        {"invalid bloom enum", CubemapFace::PositiveX, 256U, badBloom, ErrorCode::InvalidSettings, "render.bloomMode"},
        {"NaN exposure", CubemapFace::PositiveX, 256U, badExposure, ErrorCode::InvalidSettings, "render.exposure"}
    };
    for (const InvalidCase& ic : cases)
    {
        auto res = r->RenderCubemapFace(ic.Face, ic.Size, ic.Settings);
        Check(!res.HasValue(), ic.Label);
        if (res.HasError())
        {
            Check(res.Error().Code == ic.ExpectedCode, "invalid case ErrorCode matches");
            Check(res.Error().Field.has_value() && *res.Error().Field == ic.ExpectedField, "invalid case Field matches");
        }
        StateSnapshot afterState;
        afterState.Capture(context);
        Check(StatesMatch(beforeState, afterState), "caller state unchanged after invalid face export");
        Check(r->GetStatistics() == statsBefore, "statistics unchanged after invalid face export");
    }

    // Non-removal simulated E_FAIL: maps to RenderInitializationFailed, no latch, next face render succeeds.
    SetSimulatedRenderFailureForTesting(r.get(), static_cast<long>(0x80004005L)); // E_FAIL
    auto failRes = r->RenderCubemapFace(CubemapFace::PositiveZ, 256U, settings);
    Check(!failRes.HasValue() && failRes.Error().Code == ErrorCode::RenderInitializationFailed,
          "simulated E_FAIL maps to RenderInitializationFailed");
    SetSimulatedRenderFailureForTesting(r.get(), 0L);
    Check(r->GetStatistics() == statsBefore, "statistics unchanged after simulated E_FAIL");
    Check(r->RenderCubemapFace(CubemapFace::PositiveZ, 256U, settings).HasValue(),
          "next RenderCubemapFace succeeds after non-removal failure (no latch)");

    // Three removal HRESULTs latch DeviceLost with exact PlatformCode and precedence over bad args.
    const long removalHrs[3] = {
        static_cast<long>(0x887A0005UL), // DXGI_ERROR_DEVICE_REMOVED
        static_cast<long>(0x887A0007UL), // DXGI_ERROR_DEVICE_RESET
        static_cast<long>(0x887A0006UL)  // DXGI_ERROR_DEVICE_HUNG
    };
    for (long hr : removalHrs)
    {
        auto lrRes = D3D11Renderer::Create(device, context);
        Check(lrRes.HasValue(), "Create latch test renderer");
        if (!lrRes.HasValue()) continue;
        auto lr = std::move(lrRes).Value();
        Check(lr->SetCatalog(MakeCatalog({MakeStar(8, Vector3{0.0F, 0.0F, 1.0F}, -3.0F)})).HasValue(), "latch SetCatalog");
        Check(lr->ResizeTarget(300, 200).HasValue(), "latch ResizeTarget 300x200");
        SetSimulatedRenderFailureForTesting(lr.get(), hr);

        auto faceFail = lr->RenderCubemapFace(CubemapFace::PositiveY, 512U, settings);
        Check(!faceFail.HasValue() && faceFail.Error().Code == ErrorCode::DeviceRemoved,
              "simulated removal maps face render to DeviceRemoved");
        if (faceFail.HasError())
        {
            Check(faceFail.Error().PlatformCode.has_value() && *faceFail.Error().PlatformCode == static_cast<std::int64_t>(hr),
                  "DeviceRemoved face render carries exact PlatformCode");
        }
        // Clear seam: latch persists, blocks face render with bad args (latch check first), SetCatalog, ResizeTarget, Render.
        SetSimulatedRenderFailureForTesting(lr.get(), 0L);
        auto latchedBadArgs = lr->RenderCubemapFace(static_cast<CubemapFace>(99), 999U, settings);
        Check(!latchedBadArgs.HasValue() && latchedBadArgs.Error().Code == ErrorCode::DeviceRemoved,
              "latched DeviceLost takes precedence over invalid face/size on RenderCubemapFace");
        if (latchedBadArgs.HasError())
        {
            Check(latchedBadArgs.Error().Field.has_value() && *latchedBadArgs.Error().Field == "device"
                  && latchedBadArgs.Error().PlatformCode.has_value()
                  && *latchedBadArgs.Error().PlatformCode == static_cast<std::int64_t>(hr),
                  "latched error Field=device and original PlatformCode retained");
        }
        Check(!lr->SetCatalog(MakeCatalog({})).HasValue(), "latched SetCatalog still blocked");
        Check(!lr->ResizeTarget(256, 256).HasValue(), "latched ResizeTarget still blocked");

        // Caller-directed recreation on fresh instance has clean state and correct 256x256 face pixels.
        auto freshRes = D3D11Renderer::Create(device, context);
        Check(freshRes.HasValue(), "recreation fresh Create succeeds");
        if (freshRes.HasValue())
        {
            auto fresh = std::move(freshRes).Value();
            Check(fresh->GetStatistics().FrameSequence == 0U && !fresh->GetStatistics().CountsValid,
                  "recreated renderer starts with fresh statistics");
            Check(fresh->SetCatalog(MakeCatalog({MakeStar(8, Vector3{0.0F, 0.0F, 1.0F}, -3.0F)})).HasValue()
                  && fresh->ResizeTarget(300, 200).HasValue(), "recreated SetCatalog/ResizeTarget succeed");
            auto freshFace = fresh->RenderCubemapFace(CubemapFace::PositiveY, 512U, settings);
            Check(freshFace.HasValue() && freshFace.Value().IsValid(), "recreated RenderCubemapFace succeeds");
        }
    }

    // Renderer never ResizeTarget'd before face export: export works and does NOT leave face geometry recorded.
    auto ngRes = D3D11Renderer::Create(device, context);
    Check(ngRes.HasValue(), "Create no-geometry renderer");
    if (ngRes.HasValue())
    {
        auto ng = std::move(ngRes).Value();
        auto img = ng->RenderCubemapFace(CubemapFace::PositiveZ, 256U, settings);
        Check(img.HasValue() && img.Value().IsValid(), "RenderCubemapFace before ResizeTarget/SetCatalog succeeds (empty sky)");
        if (img.HasValue())
        {
            Check(CountNonBackground(img.Value()) == 0U, "empty-sky face has zero non-background pixels");
        }
        TargetFixture t{};
        Check(CreateTargetFixture(device, 256, 256, false, t), "no-geometry target 256x256");
        auto noGeomRender = ng->Render(Camera{}, settings, RenderTarget{t.Rtv.Get(), 256, 256});
        Check(!noGeomRender.HasValue() && noGeomRender.Error().Code == ErrorCode::InvalidInput
              && noGeomRender.Error().Field.has_value() && *noGeomRender.Error().Field == "target",
              "HasTargetGeometry preserved false after face export (Render still requires ResizeTarget)");
    }
}

void TestRealAndExpandedCatalogs(ID3D11Device* device, ID3D11DeviceContext* context)
{
    WindowsFileSystem fileSystem;
    StrcCatalogRepository repository(fileSystem);
    const std::filesystem::path dir = std::filesystem::path(THESTARS_SOURCE_DIR) / "assets/catalogs";

    // RealSky at 256x256 on all six faces.
    auto realLoaded = repository.Load(dir / "RealSky.bin");
    Check(realLoaded.HasValue(), "RealSky.bin loaded via StrcCatalogRepository (never skipped)");
    if (realLoaded.HasValue())
    {
        const Catalog& catalog = realLoaded.Value();
        Check(catalog.Size() == 109400U && catalog.Metadata().HeroCount == 492U,
              "RealSky count 109400 and heroes 492");
        Check(catalog.Metadata().Origin == CatalogOrigin::Hyg && catalog.Metadata().ReadOnly,
              "RealSky HYG origin and read-only flag");

        auto rRes = D3D11Renderer::Create(device, context);
        Check(rRes.HasValue(), "Create RealSky renderer");
        if (rRes.HasValue())
        {
            auto r = std::move(rRes).Value();
            Check(r->SetCatalog(catalog).HasValue(), "RealSky SetCatalog");
            Check(r->ResizeTarget(640, 360).HasValue(), "RealSky ResizeTarget 640x360 viewport");
            TargetFixture vp{};
            Check(CreateTargetFixture(device, 640, 360, false, vp), "RealSky viewport target");
            const float bg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
            context->ClearRenderTargetView(vp.Rtv.Get(), bg);
            Check(r->Render(Camera{}, RenderSettings{}, RenderTarget{vp.Rtv.Get(), 640, 360}).HasValue(),
                  "RealSky reference viewport render");
            const RenderStatistics statsBefore = r->GetStatistics();

            std::uint64_t totalNonBg = 0;
            for (int f = 0; f < 6; ++f)
            {
                auto face = r->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, RenderSettings{});
                Check(face.HasValue() && face.Value().IsValid(), "RealSky 256 face render valid");
                if (!face.HasValue()) continue;
                const std::uint64_t nonBg = CountNonBackground(face.Value());
                totalNonBg += nonBg;
                Check(nonBg > 0U, "RealSky 256 face has non-background stars");
                Check(ComputeMoments(face.Value().Pixels, 256, 256, 0, 256, 0, 256).AlphaOpaque,
                      "RealSky face alpha opaque 1.0");
                auto repeat = r->RenderCubemapFace(static_cast<CubemapFace>(f), 256U, RenderSettings{});
                Check(repeat.HasValue() && repeat.Value() == face.Value(), "RealSky face deterministic repeat");
                std::cout << "C26RealSkyFace face=" << f << " size=256 nonBackgroundPx=" << nonBg << '\n';
            }
            Check(r->GetStatistics() == statsBefore, "RealSky viewport statistics preserved across six faces");
            context->ClearRenderTargetView(vp.Rtv.Get(), bg);
            Check(r->Render(Camera{}, RenderSettings{}, RenderTarget{vp.Rtv.Get(), 640, 360}).HasValue(),
                  "RealSky viewport geometry still 640x360 after six face exports");
        }
    }

    std::cout << "C26LicenseNotice real=HYG_v42_CC_BY-SA_4.0 "
                 "expanded=HYG_CC_BY-SA_4.0_plus_Tycho2_CC_BY-NC_3.0_IGO_noncommercial_not_CC-BY-SA-only\n";

    // Expanded 250k and 400k: load/count checks plus explicit cubemap sampling (no performance claims).
    struct ExpandedSpec
    {
        const char* File;
        std::uint32_t ExpectedCount;
    };
    for (const ExpandedSpec spec : std::array<ExpandedSpec, 2>{{
        {"hyg_v42_tycho2_250k.bin", 250000U}, {"hyg_v42_tycho2_400k.bin", 400000U}}})
    {
        auto loaded = repository.Load(dir / spec.File);
        Check(loaded.HasValue(), "expanded catalog loaded via StrcCatalogRepository (never skipped)");
        if (!loaded.HasValue()) continue;
        const Catalog& catalog = loaded.Value();
        Check(catalog.Size() == spec.ExpectedCount && catalog.Metadata().HeroCount == 492U,
              "expanded catalog exact star count and 492 heroes");

        auto rRes = D3D11Renderer::Create(device, context);
        Check(rRes.HasValue(), "Create expanded renderer");
        if (!rRes.HasValue()) continue;
        auto r = std::move(rRes).Value();
        Check(r->SetCatalog(catalog).HasValue(), "expanded SetCatalog");
        Check(r->ResizeTarget(1920, 1080).HasValue(), "expanded ResizeTarget 1920x1080 viewport geometry");
        TargetFixture vp{};
        Check(CreateTargetFixture(device, 1920, 1080, false, vp), "expanded 1080p viewport target");
        const float bg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        context->ClearRenderTargetView(vp.Rtv.Get(), bg);
        Check(r->Render(Camera{}, RenderSettings{}, RenderTarget{vp.Rtv.Get(), 1920, 1080}).HasValue(),
              "expanded 1920x1080 viewport Render succeeds (content/state check, no perf claim)");
        std::vector<float> vpPx;
        Check(ReadViewportPixels(context, vp, vpPx), "expanded 1080p readback");
        std::uint64_t nonBg1080 = 0;
        for (std::size_t i = 0; i < vpPx.size(); i += 4U)
        {
            if (vpPx[i] + vpPx[i + 1] + vpPx[i + 2] > 1e-4F) ++nonBg1080;
        }
        Check(nonBg1080 > 0U, "expanded 1080p viewport non-background pixels > 0");
        const RenderStatistics statsBefore = r->GetStatistics();

        std::uint64_t nonBgFaces = 0;
        for (int f = 0; f < 6; ++f)
        {
            auto face = r->RenderCubemapFace(static_cast<CubemapFace>(f), 512U, RenderSettings{});
            Check(face.HasValue() && face.Value().IsValid() && face.Value().Width == 512U,
                  "expanded 512 face render valid");
            if (face.HasValue()) nonBgFaces += CountNonBackground(face.Value());
        }
        auto first256 = r->RenderCubemapFace(CubemapFace::PositiveZ, 256U, RenderSettings{});
        auto second256 = r->RenderCubemapFace(CubemapFace::PositiveZ, 256U, RenderSettings{});
        Check(first256.HasValue() && second256.HasValue() && first256.Value() == second256.Value(),
              "expanded 256 face deterministic repeat");
        Check(r->GetStatistics() == statsBefore, "expanded viewport statistics preserved across face exports");
        std::cout << "C26ExpandedCatalog file=" << spec.File << " stars=" << catalog.Size()
                  << " nonBg1080=" << nonBg1080 << " nonBgSixFaces512=" << nonBgFaces << '\n';
    }
}
}

int main()
{
    std::cout << "C26LicenseNotice test_executable expanded_catalogs_noncommercial_due_to_Tycho2_CC_BY-NC_3.0_IGO\n";
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_DEBUG,
        levels, 2, D3D11_SDK_VERSION, device.GetAddressOf(), &chosen, context.GetAddressOf());
    if (FAILED(hr))
    {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, device.GetAddressOf(), &chosen, context.GetAddressOf());
    }
    if (FAILED(hr) || device == nullptr || context == nullptr)
    {
        std::cerr << "Fatal: could not create WARP device\n";
        return 1;
    }

    ComPtr<ID3D11InfoQueue> infoQueue;
    const HRESULT iqHr = device->QueryInterface(__uuidof(ID3D11InfoQueue), reinterpret_cast<void**>(infoQueue.GetAddressOf()));
    const bool debugDevice = SUCCEEDED(iqHr) && infoQueue != nullptr;
    if (infoQueue != nullptr) infoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_CORRUPTION, FALSE);

    TestTypeContracts();
    TestBasisOrientationAndAllSizes(device.Get(), context.Get());
    TestCatalogRotationApplies(device.Get(), context.Get());
    TestSeamContinuity(device.Get(), context.Get());
    TestPreservationDeterminismAndAllocation(device.Get(), context.Get(), infoQueue.Get());
    TestFailuresAndRemoval(device.Get(), context.Get());
    TestRealAndExpandedCatalogs(device.Get(), context.Get());

    PrintInfoQueueCounts(infoQueue.Get(), "C26FinalInfoQueue");
    context->Flush();
    std::cout << "D3D11CubemapTests: checks=" << Checks << " failures=" << Failures
              << " debugDevice=" << (debugDevice ? 1 : 0)
              << " simulatedRemovalOnly=1 realGpuResetTriggered=0" << '\n';
    return Failures == 0 ? 0 : 1;
}
