#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderStatistics.h"
#include "TheStars/D3D11/RenderTarget.h"

#include "Core/Rendering/CoordinateTransform.h"
#include "Core/Rendering/StarProjection.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Rendering/D3D11/D3D11RenderStateScope.h"
#include "Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h"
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
        Check(!stats.FrameTimeValid && !stats.GpuTotalTimeValid && !stats.HasGpuTimings(),
            "real catalog render leaves C37 timing validity false");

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
    CheckNear(mSingle.SumG, mSingle.SumR, 1e-4, "white color G equals R");
    CheckNear(mSingle.SumB, mSingle.SumR, 1e-4, "white color B equals R");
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
        Check(maxLinearityDiff < 1e-4F, "partially overlapping stars additive linearity (max pixel diff < 1e-4)");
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
            {"SoftHdr bloom rejected", ErrorCode::InvalidInput, "render.bloomMode", 6},
            {"ACES tonemapping rejected", ErrorCode::InvalidInput, "render.toneMapping", 7},
            {"Srgb output rejected", ErrorCode::InvalidInput, "render.outputTransform", 8},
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
                case 6: s.Bloom = BloomMode::SoftHdr; break;
                case 7: s.Tonemapping = ToneMapping::ACES; break;
                case 8: s.Output = OutputTransform::Srgb; break;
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
        Check(!steadyStats.FrameTimeValid && !steadyStats.CpuGenerationTimeValid && !steadyStats.GpuTotalTimeValid
            && !steadyStats.HasGpuTimings(), "C21 leaves all timing validity flags false for C37");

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

    TestRealCatalogsAt1080p(device.Get(), context.Get());

    std::cout << "D3D11RendererTests: checks=" << Checks << " failures=" << Failures << '\n';
    if (Failures != 0)
    {
        return 1;
    }
    return 0;
}
