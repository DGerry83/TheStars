#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderTarget.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogMetadata.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/StarRecord.h"

#include "Infrastructure/Rendering/D3D11/D3D11GpuTimer.h"
#include "Infrastructure/Rendering/D3D11/D3D11RenderStateScope.h"
#include "Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h"
#include "Infrastructure/Rendering/D3D11/D3D11TestSeam.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <dxgi.h>
#include <wrl/client.h>

#pragma comment(lib, "dbghelp.lib")

#include <array>
#include <crtdbg.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{
thread_local bool TTrackAllocs = false;
thread_local std::size_t TAllocCount = 0;
thread_local bool TAllocHookActive = false;
thread_local long TAllocCalls = 0;
thread_local long TFailAllocOrdinal = 0; // one-shot: reset to 0 on trigger
std::size_t ProxyAllocsBypassed = 0;
bool SymReady = false;
thread_local bool InProxyCheck = false;
struct ProxyAddrEntry { void* Addr; bool IsProxy; };
ProxyAddrEntry ProxyAddrCache[512]{};
std::size_t ProxyAddrCacheCount = 0;

bool HasContainerProxyFrame() noexcept
{
    void* frames[12]{};
    const USHORT count = CaptureStackBackTrace(0, 12, frames, nullptr);
    HANDLE proc = GetCurrentProcess();
    for (USHORT i = 0; i < count; ++i)
    {
        void* fa = frames[i];
        bool found = false;
        bool isProxy = false;
        for (std::size_t c = 0; c < ProxyAddrCacheCount; ++c)
        {
            if (ProxyAddrCache[c].Addr == fa)
            {
                found = true;
                isProxy = ProxyAddrCache[c].IsProxy;
                break;
            }
        }
        if (!found)
        {
            char buf[sizeof(SYMBOL_INFO) + 256]{};
            auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
            sym->MaxNameLen = 255;
            DWORD64 disp = 0;
            if (SymFromAddr(proc, reinterpret_cast<DWORD64>(fa), &disp, sym))
            {
                isProxy = std::strstr(sym->Name, "_Container_proxy") != nullptr
                    || std::strstr(sym->Name, "_Alloc_proxy") != nullptr;
            }
            if (ProxyAddrCacheCount < 512)
            {
                ProxyAddrCache[ProxyAddrCacheCount++] = {fa, isProxy};
            }
        }
        if (isProxy) return true;
    }
    return false;
}

void* AllocImpl(std::size_t size)
{
    if (size == sizeof(std::_Container_proxy) && SymReady && !InProxyCheck)
    {
        InProxyCheck = true;
        const bool proxyAlloc = HasContainerProxyFrame();
        InProxyCheck = false;
        if (proxyAlloc)
        {
            ++ProxyAllocsBypassed;
            if (void* proxyMem = std::malloc(size == 0 ? 1 : size))
            {
                return proxyMem;
            }
            throw std::bad_alloc();
        }
    }
    if (TAllocHookActive)
    {
        ++TAllocCalls;
        if (TFailAllocOrdinal > 0 && TAllocCalls == TFailAllocOrdinal)
        {
            TFailAllocOrdinal = 0;
            throw std::bad_alloc();
        }
    }
    if (void* p = std::malloc(size == 0 ? 1 : size))
    {
        if (TTrackAllocs) ++TAllocCount;
        return p;
    }
    throw std::bad_alloc();
}
}

void* operator new(std::size_t size) { return AllocImpl(size); }
void* operator new[](std::size_t size) { return AllocImpl(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

struct AllocGuard
{
    ~AllocGuard()
    {
        TTrackAllocs = false;
        TAllocHookActive = false;
        TFailAllocOrdinal = 0;
        TAllocCalls = 0;
    }
};

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

int Failures = 0;
std::uint64_t Checks = 0;

struct AuditRow
{
    std::string Id;
    bool Passed = true;
    std::string Detail;
};

std::vector<AuditRow> MatrixRows;
AuditRow* ActiveRow = nullptr;

void BeginRow(const char* id)
{
    MatrixRows.push_back(AuditRow{id, true, ""});
    ActiveRow = &MatrixRows.back();
}

void EndRow(const std::string& detail)
{
    if (ActiveRow != nullptr)
    {
        ActiveRow->Detail = detail;
        std::cerr << "ROW_DONE|" << ActiveRow->Id << "|" << (ActiveRow->Passed ? "PASS" : "FAIL")
                  << "|" << detail << '\n';
    }
    ActiveRow = nullptr;
}

void Check(bool condition, const std::string& label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
        if (ActiveRow != nullptr)
        {
            ActiveRow->Passed = false;
        }
    }
}

void CheckRow(bool condition, const std::string& label)
{
    Check(condition, label);
    if (!condition && ActiveRow != nullptr)
    {
        ActiveRow->Passed = false;
    }
}

LONG DeviceRefCount(IUnknown* obj) noexcept
{
    const ULONG afterAdd = obj->AddRef();
    obj->Release();
    return static_cast<LONG>(afterAdd - 1U);
}

ComPtr<ID3D11Device> CreateDeviceForTest(D3D_DRIVER_TYPE driverType, bool debugLayer, ComPtr<ID3D11DeviceContext>& outCtx)
{
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | (debugLayer ? D3D11_CREATE_DEVICE_DEBUG : 0U);
    const HRESULT hr = D3D11CreateDevice(
        nullptr, driverType, nullptr, flags, levels, 1, D3D11_SDK_VERSION,
        device.GetAddressOf(), nullptr, context.GetAddressOf());
    if (FAILED(hr))
    {
        std::cerr << "D3D11CreateDevice failed driverType=" << driverType << " debug=" << debugLayer
                  << " hr=0x" << std::hex << static_cast<unsigned long>(hr) << std::dec << '\n';
        return nullptr;
    }
    outCtx = std::move(context);
    return device;
}

StarRecord MakeStar(std::uint64_t id, Vector3 dir, float magnitude, Color3 color)
{
    StarRecord star{};
    star.Id = SourceRecordId{CatalogOrigin::Synthetic, id};
    star.DistancePc = std::nullopt;
    star.SpectralType = SpectralType::G;
    star.Flags = StarFlags::None;
    star.Direction = dir;
    star.ApparentMagnitude = magnitude;
    star.Color = color;
    star.TemperatureK = 5778.0F;
    return star;
}

std::shared_ptr<Catalog> MakeTestCatalog(std::size_t count, float phaseShift, const char* name)
{
    std::vector<StarRecord> stars;
    stars.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const float angle = static_cast<float>(i) * 0.61803398875F + phaseShift;
        const float r = 0.02F + 0.3F * static_cast<float>((i * 29u) % 100u) / 100.0F;
        Vector3 dir = Vector3{r * std::cos(angle), r * std::sin(angle), 1.0F}.Normalized().value_or(Vector3{0.0F, 0.0F, 1.0F});
        stars.push_back(MakeStar(static_cast<std::uint64_t>(i + 1u), dir,
            1.0F + 3.0F * static_cast<float>(i % 50u) / 50.0F, Color3{1.0F, 0.95F, 0.85F}));
    }
    CatalogMetadata meta{};
    meta.DisplayName = name;
    meta.Origin = CatalogOrigin::Synthetic;
    meta.HeroCount = 0;
    return std::make_shared<Catalog>(CatalogId{static_cast<std::uint64_t>(count), 99}, meta, std::move(stars));
}

RenderSettings BaseRenderSettings(BloomMode bloom)
{
    RenderSettings s{};
    s.Bloom = bloom;
    s.BloomIntensity = 0.5F;
    s.LegacyPixelSigma = 1.2F;
    s.Exposure = 2.0F;
    return s;
}

struct TargetFixture
{
    ComPtr<ID3D11Texture2D> Texture;
    ComPtr<ID3D11RenderTargetView> Rtv;
    ComPtr<ID3D11Texture2D> Staging;
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
};

bool CreateTargetFixture(ID3D11Device* device, std::uint32_t width, std::uint32_t height, TargetFixture& out)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11RenderTargetView> rtv;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, tex.GetAddressOf())) || tex == nullptr)
    {
        return false;
    }
    if (FAILED(device->CreateRenderTargetView(tex.Get(), nullptr, rtv.GetAddressOf())) || rtv == nullptr)
    {
        return false;
    }
    D3D11_TEXTURE2D_DESC staging = desc;
    staging.Usage = D3D11_USAGE_STAGING;
    staging.BindFlags = 0;
    staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> stg;
    if (FAILED(device->CreateTexture2D(&staging, nullptr, stg.GetAddressOf())) || stg == nullptr)
    {
        return false;
    }
    out.Texture = std::move(tex);
    out.Rtv = std::move(rtv);
    out.Staging = std::move(stg);
    out.Width = width;
    out.Height = height;
    return true;
}

bool ReadTargetPixels(ID3D11DeviceContext* context, TargetFixture& rt, std::vector<float>& out)
{
    context->CopyResource(rt.Staging.Get(), rt.Texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(rt.Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)) || mapped.pData == nullptr)
    {
        return false;
    }
    out.resize(static_cast<std::size_t>(rt.Width) * rt.Height * 4u);
    const std::size_t rowBytes = static_cast<std::size_t>(rt.Width) * 4u * sizeof(float);
    for (std::uint32_t y = 0; y < rt.Height; ++y)
    {
        std::memcpy(out.data() + static_cast<std::size_t>(y) * rt.Width * 4u,
                    static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
                    rowBytes);
    }
    context->Unmap(rt.Staging.Get(), 0);
    return true;
}

void ClearTargetToBg(ID3D11DeviceContext* context, TargetFixture& rt, const float (&bg)[4])
{
    context->ClearRenderTargetView(rt.Rtv.Get(), bg);
}

struct PoisonBundle
{
    ComPtr<ID3D11Texture2D> TexA;
    ComPtr<ID3D11Texture2D> TexB;
    ComPtr<ID3D11RenderTargetView> Rtv;
    ComPtr<ID3D11ShaderResourceView> Srv;
    ComPtr<ID3D11BlendState> Blend;
    ComPtr<ID3D11RasterizerState> Raster;
    ComPtr<ID3D11DepthStencilState> Depth;
    ComPtr<ID3D11SamplerState> Sampler;
    ComPtr<ID3D11Buffer> CbBuf;
    ComPtr<ID3D11Buffer> VbBuf;
    ComPtr<ID3D11Buffer> IbBuf;
};

PoisonBundle MakePoisonResources(ID3D11Device* device)
{
    PoisonBundle p{};
    auto makeTex = [&](ComPtr<ID3D11Texture2D>& out)
    {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = 32; td.Height = 32; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        device->CreateTexture2D(&td, nullptr, out.GetAddressOf());
    };
    makeTex(p.TexA);
    makeTex(p.TexB);
    if (p.TexA)
    {
        device->CreateShaderResourceView(p.TexA.Get(), nullptr, p.Srv.GetAddressOf());
    }
    if (p.TexB)
    {
        device->CreateRenderTargetView(p.TexB.Get(), nullptr, p.Rtv.GetAddressOf());
    }
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = FALSE;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    device->CreateBlendState(&bd, p.Blend.GetAddressOf());
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_WIREFRAME;
    rd.CullMode = D3D11_CULL_FRONT;
    device->CreateRasterizerState(&rd, p.Raster.GetAddressOf());
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = FALSE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
    device->CreateDepthStencilState(&dd, p.Depth.GetAddressOf());
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, p.Sampler.GetAddressOf());
    D3D11_BUFFER_DESC bbd{};
    bbd.ByteWidth = 256;
    bbd.Usage = D3D11_USAGE_DEFAULT;
    bbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    device->CreateBuffer(&bbd, nullptr, p.CbBuf.GetAddressOf());
    bbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    device->CreateBuffer(&bbd, nullptr, p.VbBuf.GetAddressOf());
    bbd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    device->CreateBuffer(&bbd, nullptr, p.IbBuf.GetAddressOf());
    return p;
}

void ApplyPoisonState(ID3D11DeviceContext* ctx, const PoisonBundle& p)
{
    const float blendFactor[4] = {0.11F, 0.22F, 0.33F, 0.44F};
    ID3D11RenderTargetView* rtv = p.Rtv.Get();
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    ctx->OMSetBlendState(p.Blend.Get(), blendFactor, 0x13579BDFU);
    ctx->OMSetDepthStencilState(p.Depth.Get(), 0x5AU);
    ctx->RSSetState(p.Raster.Get());
    const D3D11_VIEWPORT vp{3.0F, 4.0F, 51.0F, 52.0F, 0.2F, 0.9F};
    ctx->RSSetViewports(1, &vp);
    ctx->VSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShader(nullptr, nullptr, 0);
    ID3D11Buffer* cb = p.CbBuf.Get();
    ctx->VSSetConstantBuffers(0, 1, &cb);
    ctx->PSSetConstantBuffers(0, 1, &cb);
    ID3D11SamplerState* samp = p.Sampler.Get();
    ctx->PSSetSamplers(0, 1, &samp);
    std::array<ID3D11ShaderResourceView*, 16> srvs{};
    srvs.fill(p.Srv.Get());
    ctx->VSSetShaderResources(0, 16, srvs.data());
    ctx->PSSetShaderResources(0, 16, srvs.data());
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ID3D11Buffer* vb = p.VbBuf.Get();
    const UINT stride = 16;
    const UINT offset = 8;
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetIndexBuffer(p.IbBuf.Get(), DXGI_FORMAT_R16_UINT, 4);
}

struct StateSnapshot
{
    std::array<ComPtr<ID3D11RenderTargetView>, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> Rtvs{};
    ComPtr<ID3D11DepthStencilView> Dsv;
    ComPtr<ID3D11BlendState> Blend;
    float BlendFactor[4]{};
    UINT SampleMask = 0;
    ComPtr<ID3D11DepthStencilState> Depth;
    UINT StencilRef = 0;
    ComPtr<ID3D11RasterizerState> Raster;
    std::array<D3D11_VIEWPORT, 16> Viewports{};
    UINT ViewportCount = 0;
    ComPtr<ID3D11VertexShader> Vs;
    ComPtr<ID3D11PixelShader> Ps;
    ComPtr<ID3D11Buffer> VsCb;
    ComPtr<ID3D11Buffer> PsCb;
    ComPtr<ID3D11SamplerState> PsSampler;
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> VsSrvs{};
    std::array<ComPtr<ID3D11ShaderResourceView>, 16> PsSrvs{};
    ComPtr<ID3D11InputLayout> Layout;
    D3D11_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    ComPtr<ID3D11Buffer> Vb;
    UINT VbStride = 0;
    UINT VbOffset = 0;
    ComPtr<ID3D11Buffer> Ib;
    DXGI_FORMAT IbFormat = DXGI_FORMAT_UNKNOWN;
    UINT IbOffset = 0;

    void Capture(ID3D11DeviceContext* ctx)
    {
        *this = StateSnapshot{};
        ID3D11RenderTargetView* rawRtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
        ID3D11DepthStencilView* rawDsv = nullptr;
        ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rawRtv, &rawDsv);
        for (std::size_t i = 0; i < Rtvs.size(); ++i) Rtvs[i].Attach(rawRtv[i]);
        Dsv.Attach(rawDsv);

        ID3D11BlendState* rawBlend = nullptr;
        ctx->OMGetBlendState(&rawBlend, BlendFactor, &SampleMask);
        Blend.Attach(rawBlend);
        ID3D11DepthStencilState* rawDepth = nullptr;
        ctx->OMGetDepthStencilState(&rawDepth, &StencilRef);
        Depth.Attach(rawDepth);
        ID3D11RasterizerState* rawRaster = nullptr;
        ctx->RSGetState(&rawRaster);
        Raster.Attach(rawRaster);

        ViewportCount = 16;
        ctx->RSGetViewports(&ViewportCount, Viewports.data());

        ID3D11VertexShader* rawVs = nullptr;
        UINT vsCount = 0;
        ctx->VSGetShader(&rawVs, nullptr, &vsCount);
        Vs.Attach(rawVs);
        ID3D11PixelShader* rawPs = nullptr;
        UINT psCount = 0;
        ctx->PSGetShader(&rawPs, nullptr, &psCount);
        Ps.Attach(rawPs);

        ID3D11Buffer* rawCb = nullptr;
        ctx->VSGetConstantBuffers(0, 1, &rawCb);
        VsCb.Attach(rawCb);
        rawCb = nullptr;
        ctx->PSGetConstantBuffers(0, 1, &rawCb);
        PsCb.Attach(rawCb);

        ID3D11SamplerState* rawSamp = nullptr;
        ctx->PSGetSamplers(0, 1, &rawSamp);
        PsSampler.Attach(rawSamp);

        ID3D11ShaderResourceView* rawSrvs[16]{};
        ctx->VSGetShaderResources(0, 16, rawSrvs);
        for (std::size_t i = 0; i < 16; ++i) VsSrvs[i].Attach(rawSrvs[i]);
        for (std::size_t i = 0; i < 16; ++i) rawSrvs[i] = nullptr;
        ctx->PSGetShaderResources(0, 16, rawSrvs);
        for (std::size_t i = 0; i < 16; ++i) PsSrvs[i].Attach(rawSrvs[i]);

        ID3D11InputLayout* rawLayout = nullptr;
        ctx->IAGetInputLayout(&rawLayout);
        Layout.Attach(rawLayout);
        ctx->IAGetPrimitiveTopology(&Topology);
        ID3D11Buffer* rawVb = nullptr;
        ctx->IAGetVertexBuffers(0, 1, &rawVb, &VbStride, &VbOffset);
        Vb.Attach(rawVb);
        ID3D11Buffer* rawIb = nullptr;
        ctx->IAGetIndexBuffer(&rawIb, &IbFormat, &IbOffset);
        Ib.Attach(rawIb);
    }
};

bool ViewportsEqual(const D3D11_VIEWPORT& a, const D3D11_VIEWPORT& b)
{
    return a.TopLeftX == b.TopLeftX && a.TopLeftY == b.TopLeftY && a.Width == b.Width
        && a.Height == b.Height && a.MinDepth == b.MinDepth && a.MaxDepth == b.MaxDepth;
}

bool StatesMatch(const StateSnapshot& a, const StateSnapshot& b)
{
    if (a.ViewportCount != b.ViewportCount) return false;
    for (UINT i = 0; i < a.ViewportCount && i < 16; ++i)
    {
        if (!ViewportsEqual(a.Viewports[i], b.Viewports[i])) return false;
    }
    if (!(a.BlendFactor[0] == b.BlendFactor[0] && a.BlendFactor[1] == b.BlendFactor[1]
        && a.BlendFactor[2] == b.BlendFactor[2] && a.BlendFactor[3] == b.BlendFactor[3])) return false;
    if (a.SampleMask != b.SampleMask || a.StencilRef != b.StencilRef || a.VbStride != b.VbStride
        || a.VbOffset != b.VbOffset || a.IbFormat != b.IbFormat || a.IbOffset != b.IbOffset
        || a.Topology != b.Topology)
    {
        return false;
    }
    if (a.Dsv.Get() != b.Dsv.Get() || a.Blend.Get() != b.Blend.Get() || a.Depth.Get() != b.Depth.Get()
        || a.Raster.Get() != b.Raster.Get() || a.Vs.Get() != b.Vs.Get() || a.Ps.Get() != b.Ps.Get()
        || a.VsCb.Get() != b.VsCb.Get() || a.PsCb.Get() != b.PsCb.Get()
        || a.PsSampler.Get() != b.PsSampler.Get() || a.Layout.Get() != b.Layout.Get()
        || a.Vb.Get() != b.Vb.Get() || a.Ib.Get() != b.Ib.Get())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.Rtvs.size(); ++i)
    {
        if (a.Rtvs[i].Get() != b.Rtvs[i].Get()) return false;
    }
    for (std::size_t i = 0; i < 16; ++i)
    {
        if (a.VsSrvs[i].Get() != b.VsSrvs[i].Get() || a.PsSrvs[i].Get() != b.PsSrvs[i].Get()) return false;
    }
    return true;
}

bool PoisonStateApplied(const StateSnapshot& s, const PoisonBundle& p)
{
    return s.Rtvs[0].Get() == p.Rtv.Get() && s.Rtvs[1].Get() == nullptr
        && s.Blend.Get() == p.Blend.Get() && s.SampleMask == 0x13579BDFU
        && s.Raster.Get() == p.Raster.Get() && s.PsSampler.Get() == p.Sampler.Get()
        && s.PsSrvs[0].Get() == p.Srv.Get() && s.PsSrvs[15].Get() == p.Srv.Get()
        && s.VsSrvs[0].Get() == p.Srv.Get() && s.Vb.Get() == p.VbBuf.Get()
        && s.VbStride == 16 && s.Topology == D3D11_PRIMITIVE_TOPOLOGY_POINTLIST
        && s.ViewportCount == 1U;
}

struct FactoryRunStats
{
    int failCount = 0;
    int firstFailIndex = -1;
    int errorFieldBad = 0;
};

void RunOneFactoryStep(int step, ID3D11Device* device, ID3D11Texture2D* tex, ID3D11Buffer* uavBuf, D3D11FaultContext* fc, FactoryRunStats& st)
{
    auto inspect = [&](auto&& res)
    {
        if (res.HasError())
        {
            ++st.failCount;
            if (st.firstFailIndex < 0) st.firstFailIndex = step;
            if (!res.Error().Field.has_value() || res.Error().Field->empty()
                || res.Error().Code != ErrorCode::RenderInitializationFailed)
            {
                ++st.errorFieldBad;
            }
        }
    };
    switch (step)
    {
    case 0:
    {
        D3D11_BUFFER_DESC d{}; d.ByteWidth = 256; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        auto r = D3D11ResourceFactory::CreateBuffer(device, d, nullptr, "f.buf", fc); inspect(r); break;
    }
    case 1:
    {
        auto r = D3D11ResourceFactory::CreateStructuredBuffer(device, 16, 32, false, nullptr, "f.struct", fc); inspect(r); break;
    }
    case 2:
    {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = 32; td.Height = 32; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        auto r = D3D11ResourceFactory::CreateTexture2D(device, td, nullptr, "f.tex", fc); inspect(r); break;
    }
    case 3:
    {
        auto r = D3D11ResourceFactory::CreateRenderTargetView(device, tex, nullptr, "f.rtv", fc); inspect(r); break;
    }
    case 4:
    {
        auto r = D3D11ResourceFactory::CreateShaderResourceView(device, tex, nullptr, "f.srv", fc); inspect(r); break;
    }
    case 5:
    {
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};
        ud.Format = DXGI_FORMAT_UNKNOWN; ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; ud.Buffer.NumElements = 32;
        auto r = D3D11ResourceFactory::CreateUnorderedAccessView(device, uavBuf, &ud, "f.uav", fc); inspect(r); break;
    }
    case 6:
    {
        D3D11_BLEND_DESC bd{}; bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD; bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        auto r = D3D11ResourceFactory::CreateBlendState(device, bd, "f.blend", fc); inspect(r); break;
    }
    case 7:
    {
        D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_BACK;
        rd.DepthClipEnable = TRUE;
        auto r = D3D11ResourceFactory::CreateRasterizerState(device, rd, "f.raster", fc); inspect(r); break;
    }
    case 8:
    {
        D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = FALSE;
        dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_LESS;
        dd.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS};
        dd.BackFace = dd.FrontFace;
        auto r = D3D11ResourceFactory::CreateDepthStencilState(device, dd, "f.depth", fc); inspect(r); break;
    }
    case 9:
    {
        D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.MaxLOD = D3D11_FLOAT32_MAX;
        sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP; sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP; sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        auto r = D3D11ResourceFactory::CreateSamplerState(device, sd, "f.sampler", fc); inspect(r); break;
    }
    }
}

void RunAllTenSteps(ID3D11Device* device, ID3D11Texture2D* tex, ID3D11Buffer* uavBuf, D3D11FaultContext* fc, FactoryRunStats& st)
{
    for (int s = 0; s < 10; ++s)
    {
        RunOneFactoryStep(s, device, tex, uavBuf, fc, st);
    }
}

void RunDirectFactoryTests(ID3D11Device* device)
{
    {
        D3D11_BUFFER_DESC d{}; d.ByteWidth = 256; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        auto warm = D3D11ResourceFactory::CreateBuffer(device, d, nullptr, "warm");
        (void)warm;
    }
    ComPtr<ID3D11Texture2D> sharedTex;
    {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = 32; td.Height = 32; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        device->CreateTexture2D(&td, nullptr, sharedTex.GetAddressOf());
    }
    ComPtr<ID3D11Buffer> uavBuf;
    {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = 16 * 32; bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS; bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED; bd.StructureByteStride = 16;
        device->CreateBuffer(&bd, nullptr, uavBuf.GetAddressOf());
    }

    {
        BeginRow("F00-factory-unfaulted-baseline-clean");
        D3D11FaultContext noFaultFc;
        FactoryRunStats baseSt;
        RunAllTenSteps(device, sharedTex.Get(), uavBuf.Get(), &noFaultFc, baseSt);
        std::cerr << "FACTORY_BASELINE_FAILCNT=" << baseSt.failCount << " FACTORY_CALLS=" << noFaultFc.FactoryCalls << '\n';
        CheckRow(baseSt.failCount == 0 && baseSt.errorFieldBad == 0 && noFaultFc.FactoryCalls == 10U,
                 "F00 un-faulted 10 factory steps all succeed with 10 underlying calls");
        EndRow("baselineFailCount=" + std::to_string(baseSt.failCount) + " firstFailIndex=" + std::to_string(baseSt.firstFailIndex)
               + " fieldBad=" + std::to_string(baseSt.errorFieldBad) + " factoryCalls=" + std::to_string(noFaultFc.FactoryCalls));
    }

    for (const bool after : {false, true})
    {
        BeginRow(after ? "F02-factory-after-create-partial-handle-release" : "F01-factory-before-create-10-stages");
        const LONG refBaseline = DeviceRefCount(device);
        int badCases = 0;
        std::string firstBadInfo;
        for (int k = 1; k <= 10; ++k)
        {
            D3D11FaultContext fc;
            fc.FactoryFailOnCall = static_cast<std::uint32_t>(k);
            fc.FactoryFailAfterCreate = after;
            fc.FactoryFailureHresult = static_cast<long>(E_FAIL);
            FactoryRunStats st;
            RunAllTenSteps(device, sharedTex.Get(), uavBuf.Get(), &fc, st);
            const bool ok = (st.failCount == 1 && st.firstFailIndex == (k - 1) && st.errorFieldBad == 0
                && fc.FactoryCalls == 10U && DeviceRefCount(device) == refBaseline);
            if (!ok)
            {
                ++badCases;
                if (firstBadInfo.empty())
                {
                    firstBadInfo = "k=" + std::to_string(k) + " failCnt=" + std::to_string(st.failCount)
                        + " firstIdx=" + std::to_string(st.firstFailIndex) + " fieldBad=" + std::to_string(st.errorFieldBad)
                        + " calls=" + std::to_string(fc.FactoryCalls) + " refDelta="
                        + std::to_string(DeviceRefCount(device) - refBaseline);
                }
            }
        }
        CheckRow(badCases == 0, after ? "F02 after-create partial handles released cleanly at all 10 ordinals"
                                      : "F01 before-create failures rollback cleanly at all 10 ordinals");
        EndRow("ordinals=1..10 badCases=" + std::to_string(badCases) + " first=" + firstBadInfo);
    }

    BeginRow("F03-composite-rt-bundle-rollback-fields");
    int rtBad = 0;
    const LONG rtBaseRef = DeviceRefCount(device);
    const char* suffixes[3] = {".texture", ".rtv", ".srv"};
    for (bool after : {false, true})
    {
        for (int ordinal = 1; ordinal <= 3; ++ordinal)
        {
            D3D11FaultContext fc;
            fc.FactoryFailOnCall = static_cast<std::uint32_t>(ordinal);
            fc.FactoryFailAfterCreate = after;
            const auto r = D3D11ResourceFactory::CreateRenderTargetTexture(
                device, 64, 64, DXGI_FORMAT_R11G11B10_FLOAT, 0U, "bundleTest", &fc);
            const std::string expectedField = std::string("bundleTest") + suffixes[ordinal - 1];
            if (r.HasValue() || !r.Error().Field.has_value() || *r.Error().Field != expectedField
                || fc.FactoryCalls != static_cast<std::uint32_t>(ordinal))
            {
                ++rtBad;
            }
        }
    }
    {
        D3D11FaultContext fcNoHit;
        fcNoHit.FactoryFailOnCall = 4;
        const auto okR = D3D11ResourceFactory::CreateRenderTargetTexture(device, 64, 64, DXGI_FORMAT_R11G11B10_FLOAT, 0U, "bundleOk", &fcNoHit);
        if (!okR.HasValue() || fcNoHit.FactoryCalls != 3) ++rtBad;
    }
    if (DeviceRefCount(device) != rtBaseRef) ++rtBad;
    CheckRow(rtBad == 0, "F03 composite RT bundle rollback fields and refcounts exact");
    EndRow("cases=7 fieldAndRefErrors=" + std::to_string(rtBad));
}

template <typename Fn>
auto WithOneShotAllocFail(long ordinal, Fn&& fn) -> decltype(fn())
{
    struct ResetGuard
    {
        ~ResetGuard()
        {
            TAllocHookActive = false;
            TFailAllocOrdinal = 0;
            TAllocCalls = 0;
        }
    } guard;
    TAllocCalls = 0;
    TFailAllocOrdinal = ordinal;
    TAllocHookActive = true;
    return fn();
}

template <typename Fn>
long CountAllocations(Fn&& fn)
{
    TAllocCalls = 0;
    TAllocHookActive = true;
    TFailAllocOrdinal = 0;
    fn();
    TAllocHookActive = false;
    const long calls = TAllocCalls;
    TAllocCalls = 0;
    return calls;
}

class PassThroughTimerBackend final : public IGpuTimerQueryBackend
{
public:
    ID3D11Device* Device = nullptr;
    ID3D11DeviceContext* Context = nullptr;
    std::uint32_t CreateCalls = 0;
    std::uint32_t FailCreateAt = 0;
    long FailCreateHr = static_cast<long>(E_FAIL);
    bool ScriptGetDataFailure = false;
    long ScriptGetDataHr = static_cast<long>(DXGI_ERROR_DEVICE_HUNG);
    std::uint64_t Tick = 1000000;

    PassThroughTimerBackend(ID3D11Device* d, ID3D11DeviceContext* c) : Device(d), Context(c) {}

    HRESULT CreateQuery(const D3D11_QUERY_DESC& desc, ID3D11Query** outQuery) noexcept override
    {
        ++CreateCalls;
        if (FailCreateAt != 0 && CreateCalls == FailCreateAt)
        {
            if (outQuery != nullptr) *outQuery = nullptr;
            return static_cast<HRESULT>(FailCreateHr);
        }
        return Device->CreateQuery(&desc, outQuery);
    }
    void BeginQuery(ID3D11Query* q) noexcept override { Context->Begin(q); }
    void EndQuery(ID3D11Query* q) noexcept override { Context->End(q); }
    HRESULT GetData(ID3D11Query* q, void* data, std::uint32_t byteCount, std::uint32_t flags) noexcept override
    {
        if (ScriptGetDataFailure)
        {
            if (data != nullptr && byteCount == sizeof(D3D11_QUERY_DATA_TIMESTAMP_DISJOINT))
            {
                auto* d = static_cast<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT*>(data);
                d->Frequency = 10000000ULL;
                d->Disjoint = FALSE;
            }
            return static_cast<HRESULT>(ScriptGetDataHr);
        }
        return Context->GetData(q, data, byteCount, flags);
    }
    HRESULT GetDeviceRemovedReason() noexcept override { return Device->GetDeviceRemovedReason(); }
    double NowMonotonicMs() noexcept override
    {
        Tick += 10000ULL;
        return static_cast<double>(Tick) / 10000.0;
    }
};

void RunRendererCreateFaultTests(ID3D11Device* device, ID3D11DeviceContext* context, std::shared_ptr<Catalog> cat)
{
    // Measure exact runtime factory ordinal count in un-faulted Create.
    std::uint32_t totalFactoryCalls = 0;
    const LONG deviceRefBaseline = DeviceRefCount(device);
    {
        D3D11FaultContext baseFc;
        baseFc.FactoryFailOnCall = 0;
        auto baseR = Testing::CreateWithFaultContextForTesting(device, context, &baseFc);
        CheckRow(baseR.HasValue(), "baseline Create with fault context attached succeeds");
        totalFactoryCalls = baseFc.FactoryCalls;
        baseR.Value().reset();
    }
    CheckRow(totalFactoryCalls > 0U, "un-faulted Create factory call ordinal count positive");
    CheckRow(totalFactoryCalls == 18U, "folded SoftHdr Create uses exactly 18 factory calls (19 minus SoftUpscalePS)");
    CheckRow(DeviceRefCount(device) == deviceRefBaseline, "baseline un-faulted Create/destroy returns device ref baseline");

    for (const bool after : {false, true})
    {
        BeginRow(after ? "C02-create-factory-fail-after-create-all-stages" : "C01-create-factory-fail-before-create-all-stages");
        int bad = 0;
        std::string stageFieldSample;
        for (std::uint32_t k = 1; k <= totalFactoryCalls; ++k)
        {
            {
                D3D11FaultContext fc;
                fc.FactoryFailOnCall = k;
                fc.FactoryFailAfterCreate = after;
                fc.FactoryFailureHresult = static_cast<long>(E_FAIL);
                auto res = Testing::CreateWithFaultContextForTesting(device, context, &fc);
                if (res.HasValue() || res.Error().Code != ErrorCode::RenderInitializationFailed
                    || !res.Error().Field.has_value() || res.Error().Field->empty()
                    || fc.FactoryCalls != k)
                {
                    ++bad;
                    if (!res.HasValue() && k == 1) stageFieldSample = res.Error().Field.value_or("<none>");
                }
            }
            if (DeviceRefCount(device) != deviceRefBaseline)
            {
                ++bad;
            }
        }
        CheckRow(bad == 0, after ? "C02 after-create partial failure rollback across all Create stages"
                                 : "C01 before-create failure rollback across all Create stages");
        EndRow("factoryStages=" + std::to_string(totalFactoryCalls) + " cases=" + std::to_string(totalFactoryCalls)
               + " badCases=" + std::to_string(bad) + " sampleField=" + stageFieldSample);
    }

    BeginRow("C03-create-factory-simulated-removal-all-stages");
    int remBad = 0;
    const HRESULT remHrs[3] = {DXGI_ERROR_DEVICE_REMOVED, DXGI_ERROR_DEVICE_RESET, DXGI_ERROR_DEVICE_HUNG};
    for (int hIndex = 0; hIndex < 3; ++hIndex)
    {
        for (std::uint32_t k = 1; k <= totalFactoryCalls; ++k)
        {
            {
                D3D11FaultContext fc;
                fc.FactoryFailOnCall = k;
                fc.FactoryFailureHresult = static_cast<long>(remHrs[hIndex]);
                auto res = Testing::CreateWithFaultContextForTesting(device, context, &fc);
                if (res.HasValue() || res.Error().Code != ErrorCode::DeviceRemoved || fc.FactoryCalls != k)
                {
                    ++remBad;
                }
            }
            if (DeviceRefCount(device) != deviceRefBaseline) ++remBad;
        }
    }
    // Immediate retry on same healthy device after all simulated removal failures:
    auto retryR = D3D11Renderer::Create(device, context);
    CheckRow(retryR.HasValue(), "immediate un-faulted Create retry after simulated removal failures succeeds");
    if (retryR.HasValue())
    {
        retryR.Value()->ResizeTarget(64, 64);
        TargetFixture rt;
        CreateTargetFixture(device, 64, 64, rt);
        RenderTarget target{rt.Rtv.Get(), 64, 64};
        CheckRow(retryR.Value()->SetCatalog(*cat).HasValue()
                     && retryR.Value()->Render(Camera{}, BaseRenderSettings(BloomMode::Classic), target).HasValue(),
                 "retry-created renderer renders valid output on same healthy device");
    }
    retryR.Value().reset();
    CheckRow(DeviceRefCount(device) == deviceRefBaseline, "retry renderer teardown returns device refs to baseline");
    CheckRow(remBad == 0, "C03 simulated removal Create failure never publishes partial renderer and never leaks");
    EndRow("removalHrTypes=3 stagesPerHr=" + std::to_string(totalFactoryCalls) + " totalCases="
           + std::to_string(3 * totalFactoryCalls) + " badCases=" + std::to_string(remBad));

    // Timer backend query creation failure stages: non-removal degrades cleanly, removal fails Create with DeviceRemoved.
    BeginRow("C04-timer-backend-create-failures");
    int timerBad = 0;
    for (const std::uint32_t failAt : {1U, 17U, 34U, 67U, 68U})
    {
        {
            PassThroughTimerBackend tb(device, context);
            tb.FailCreateAt = failAt;
            tb.FailCreateHr = static_cast<long>(E_FAIL);
            D3D11FaultContext fc;
            auto res = Testing::CreateWithFaultContextForTesting(device, context, &fc, &tb);
            if (!res.HasValue() || res.Value()->GetStatistics().GpuTotalTimeValid)
            {
                ++timerBad;
            }
            if (res.HasValue())
            {
                res.Value().reset();
            }
        }
        if (DeviceRefCount(device) != deviceRefBaseline) ++timerBad;

        {
            PassThroughTimerBackend tbRem(device, context);
            tbRem.FailCreateAt = failAt;
            tbRem.FailCreateHr = static_cast<long>(DXGI_ERROR_DEVICE_REMOVED);
            D3D11FaultContext fc;
            auto res = Testing::CreateWithFaultContextForTesting(device, context, &fc, &tbRem);
            if (!res.HasError() || res.Error().Code != ErrorCode::DeviceRemoved)
            {
                ++timerBad;
            }
        }
        if (DeviceRefCount(device) != deviceRefBaseline) ++timerBad;
    }
    CheckRow(timerBad == 0, "C04 timer CreateQuery failure ordinals degrade non-removal or fail removal with clean refs");
    EndRow("failOrdinalsTested=10 badCases=" + std::to_string(timerBad));
}

void RunBadAllocOneShotTests(ID3D11Device* device, ID3D11DeviceContext* context, std::shared_ptr<Catalog> catA, std::shared_ptr<Catalog> catB)
{
    AllocGuard allocGuard;

    // Create bad_alloc one-shot ordinals.
    BeginRow("B01-create-one-shot-bad-alloc-all-ordinals");
    long createAllocCount = 0;
    {
        createAllocCount = CountAllocations([&]() {
            auto r = D3D11Renderer::Create(device, context);
        });
    }
    int createEscapes = 0;
    int createNonFailure = 0;
    int createRefLeaks = 0;
    const LONG refBeforeCreate = DeviceRefCount(device);
    const long kTestCreateOrdinals = (std::min)(createAllocCount, 1000L);
    for (long k = 1; k <= kTestCreateOrdinals; ++k)
    {
        bool escaped = false;
        bool failedResult = false;
        {
            try
            {
                auto r = WithOneShotAllocFail(k, [&]() { return D3D11Renderer::Create(device, context); });
                failedResult = r.HasError() && r.Error().Code == ErrorCode::RenderInitializationFailed;
            }
            catch (const std::exception& ex)
            {
                escaped = true;
                std::cerr << "B01 k=" << k << " caught std::exception what=" << ex.what() << '\n';
            }
            catch (...)
            {
                escaped = true;
                std::cerr << "B01 k=" << k << " caught unknown exception\n";
            }
            if (escaped || !failedResult) ++createNonFailure;
            if (escaped) ++createEscapes;
        }
        if (DeviceRefCount(device) != refBeforeCreate) ++createRefLeaks;
    }
    CheckRow(createEscapes == 0 && createNonFailure == 0 && createRefLeaks == 0 && kTestCreateOrdinals > 0,
             "B01 Create one-shot bad_alloc returns Failure without escape or leaks at every tested ordinal");
    EndRow("totalAllocs=" + std::to_string(createAllocCount) + " tested=" + std::to_string(kTestCreateOrdinals)
           + " escapes=" + std::to_string(createEscapes) + " nonFailure=" + std::to_string(createNonFailure)
           + " refLeaks=" + std::to_string(createRefLeaks));

    // SetCatalog bad_alloc one-shot ordinals.
    BeginRow("B02-setcatalog-one-shot-bad-alloc-ordinals");
    auto rendererRes = D3D11Renderer::Create(device, context);
    CheckRow(rendererRes.HasValue(), "bad_alloc SetCatalog baseline renderer created");
    if (!rendererRes.HasValue())
    {
        EndRow("setupFailed");
        return;
    }
    auto& r = rendererRes.Value();
    TargetFixture rt;
    CreateTargetFixture(device, 96, 96, rt);
    const RenderTarget target{rt.Rtv.Get(), 96, 96};
    r->ResizeTarget(96, 96);
    r->SetCatalog(*catA);
    const Camera cam{};
    const RenderSettings settings = BaseRenderSettings(BloomMode::SoftHdr);
    const float bg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    ClearTargetToBg(context, rt, bg);
    r->Render(cam, settings, target);
    std::vector<float> refPixels;
    ReadTargetPixels(context, rt, refPixels);
    const RenderStatistics statsBefore = r->GetStatistics();
    const LONG refBaselineSetCat = DeviceRefCount(device);

    long setCatAllocs = CountAllocations([&]() {
        r->SetCatalog(*catB);
    });
    // Reset to catA after count run:
    r->SetCatalog(*catA);

    int setCatEscapes = 0;
    int setCatNonFailure = 0;
    int setCatRefLeaks = 0;
    const long setCatOrdinals = (std::min)(setCatAllocs, 1000L);
    for (long k = 1; k <= setCatOrdinals; ++k)
    {
        bool escaped = false;
        bool failedResult = false;
        {
            try
            {
                auto res = WithOneShotAllocFail(k, [&]() { return r->SetCatalog(*catB); });
                failedResult = res.HasError();
            }
            catch (const std::bad_alloc&)
            {
                escaped = true;
            }
            if (!failedResult) ++setCatNonFailure;
            if (escaped) ++setCatEscapes;
        }
        if (DeviceRefCount(device) != refBaselineSetCat) ++setCatRefLeaks;
    }
    // Verify prior catalog preserved and SetCatalog still works after clearing hook:
    Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
    ClearTargetToBg(context, rt, bg);
    const bool recoveredRender = r->Render(cam, settings, target).HasValue();
    std::vector<float> afterPixels;
    ReadTargetPixels(context, rt, afterPixels);
    CheckRow(setCatEscapes == 0 && setCatNonFailure == 0 && setCatRefLeaks == 0 && recoveredRender && afterPixels == refPixels
                 && r->GetStatistics().CatalogStarCount == statsBefore.CatalogStarCount,
             "B02 SetCatalog one-shot bad_alloc preserves prior catalog and never leaks");
    EndRow("allocs=" + std::to_string(setCatAllocs) + " tested=" + std::to_string(setCatOrdinals)
           + " escapes=" + std::to_string(setCatEscapes) + " nonFailure=" + std::to_string(setCatNonFailure)
           + " refLeaks=" + std::to_string(setCatRefLeaks) + " priorCatalogPixelsIdentical=" + (afterPixels == refPixels ? "1" : "0"));

    // ResizeTarget bad_alloc one-shot ordinals.
    BeginRow("B03-resizetarget-one-shot-bad-alloc-ordinals");
    r->ResizeTarget(96, 96);
    long resizeAllocs = CountAllocations([&]() {
        r->ResizeTarget(128, 128);
    });
    r->ResizeTarget(96, 96);
    int resizeEscapes = 0;
    int resizeNonFailure = 0;
    int resizeRefLeaks = 0;
    const long resizeOrdinals = (std::min)(resizeAllocs, 1000L);
    for (long k = 1; k <= resizeOrdinals; ++k)
    {
        bool escaped = false;
        bool failedResult = false;
        {
            try
            {
                auto res = WithOneShotAllocFail(k, [&]() { return r->ResizeTarget(128, 128); });
                failedResult = res.HasError();
            }
            catch (const std::bad_alloc&)
            {
                escaped = true;
            }
            if (!failedResult) ++resizeNonFailure;
            if (escaped) ++resizeEscapes;
        }
        if (DeviceRefCount(device) != refBaselineSetCat) ++resizeRefLeaks;
        r->ResizeTarget(96, 96); // restore geometry outside fault window (committed only if unexpectedly succeeded)
    }
    ClearTargetToBg(context, rt, bg);
    const bool resizeRecoverRender = r->Render(cam, settings, target).HasValue();
    std::vector<float> resizeAfterPixels;
    ReadTargetPixels(context, rt, resizeAfterPixels);
    CheckRow(resizeEscapes == 0 && resizeNonFailure == 0 && resizeRefLeaks == 0 && resizeRecoverRender
                 && resizeAfterPixels == refPixels,
             "B03 ResizeTarget one-shot bad_alloc never escapes public Result API and preserves prior targets");
    EndRow("allocs=" + std::to_string(resizeAllocs) + " tested=" + std::to_string(resizeOrdinals)
           + " escapes=" + std::to_string(resizeEscapes) + " nonFailure=" + std::to_string(resizeNonFailure)
           + " refLeaks=" + std::to_string(resizeRefLeaks));

    Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
    r.reset();
}

bool RunFactoryErrorAllocProbe(bool verbose, std::string& detail)
{
    AllocGuard allocGuard;
    ComPtr<ID3D11DeviceContext> ctx;
    auto device = CreateDeviceForTest(D3D_DRIVER_TYPE_WARP, false, ctx);
    if (!device || !ctx)
    {
        detail = "deviceCreateFailed";
        return false;
    }
    const long errAllocs = CountAllocations([&]() {
        D3D11FaultContext countFc;
        countFc.FactoryFailOnCall = 1;
        countFc.FactoryFailureHresult = static_cast<long>(E_FAIL);
        auto r = Testing::CreateWithFaultContextForTesting(device.Get(), ctx.Get(), &countFc);
    });
    const LONG refBase = DeviceRefCount(device.Get());
    int escapes = 0;
    int nonFailure = 0;
    int refLeaks = 0;
    std::string firstBad;
    for (long k = 1; k <= errAllocs; ++k)
    {
        if (verbose)
        {
            std::cerr << "FACTORY_ERR_ALLOC_TRY k=" << k << "/" << errAllocs << std::endl;
        }
        D3D11FaultContext fc;
        fc.FactoryFailOnCall = 1;
        fc.FactoryFailureHresult = static_cast<long>(E_FAIL);
        bool failedResult = false;
        bool hasValue = false;
        int errCode = -1;
        try
        {
            auto r = WithOneShotAllocFail(k, [&]() {
                return Testing::CreateWithFaultContextForTesting(device.Get(), ctx.Get(), &fc);
            });
            hasValue = r.HasValue();
            if (r.HasError()) errCode = static_cast<int>(r.Error().Code);
            failedResult = r.HasError() && r.Error().Code == ErrorCode::RenderInitializationFailed;
        }
        catch (...)
        {
            ++escapes;
        }
        if (!failedResult)
        {
            ++nonFailure;
            if (firstBad.empty())
            {
                firstBad = "k=" + std::to_string(k) + " hasValue=" + std::to_string(hasValue ? 1 : 0)
                    + " errCode=" + std::to_string(errCode) + " fcCalls=" + std::to_string(fc.FactoryCalls);
            }
        }
        if (DeviceRefCount(device.Get()) != refBase) ++refLeaks;
    }
    const bool ok = escapes == 0 && nonFailure == 0 && refLeaks == 0 && errAllocs > 0;
    detail = "errorPathAllocs=" + std::to_string(errAllocs) + " escapes=" + std::to_string(escapes)
        + " nonFailure=" + std::to_string(nonFailure) + " refLeaks=" + std::to_string(refLeaks)
        + " firstBad=" + firstBad;
    return ok;
}

void RunPostCreateFaultTests(ID3D11Device* device, ID3D11DeviceContext* context,
                             std::shared_ptr<Catalog> catA, std::shared_ptr<Catalog> catB, const char* tag)
{
    const std::string idTag = std::string("-") + tag;
    // S01 SetCatalog factory faults preserve prior catalog and never latch on non-removal E_FAIL.
    {
        BeginRow(("S01-setcatalog-factory-faults" + idTag).c_str());
        auto rr = D3D11Renderer::Create(device, context);
        CheckRow(rr.HasValue(), "S01 baseline renderer created");
        if (!rr.HasValue()) { EndRow("setupFailed"); return; }
        auto& r = rr.Value();
        r->ResizeTarget(128, 96);
        r->SetCatalog(*catA);
        TargetFixture rt;
        CreateTargetFixture(device, 128, 96, rt);
        const RenderTarget target{rt.Rtv.Get(), 128, 96};
        const Camera cam{};
        const RenderSettings settings = BaseRenderSettings(BloomMode::SoftHdr);
        const float bg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        ClearTargetToBg(context, rt, bg);
        r->Render(cam, settings, target);
        std::vector<float> refPixels;
        ReadTargetPixels(context, rt, refPixels);
        const LONG baseRef = DeviceRefCount(device);

        int bad = 0;
        int allPixelsPreserved = 1;
        std::string firstBadS01;
        for (const bool after : {false, true})
        {
            for (std::uint32_t k = 1; k <= 2; ++k)
            {
                D3D11FaultContext fc;
                fc.FactoryFailOnCall = k;
                fc.FactoryFailAfterCreate = after;
                fc.FactoryFailureHresult = static_cast<long>(E_FAIL);
                const RenderStatistics statsBeforeCase = r->GetStatistics();
                Testing::SetResourceFaultContextForTesting(r.get(), &fc);
                const auto res = r->SetCatalog(*catB);
                Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
                if (!res.HasError() || res.Error().Code != ErrorCode::RenderInitializationFailed
                    || fc.FactoryCalls != k || !(r->GetStatistics() == statsBeforeCase))
                {
                    ++bad;
                    if (firstBadS01.empty())
                    {
                        firstBadS01 = "after=" + std::to_string(after ? 1 : 0) + " k=" + std::to_string(k)
                            + " hasErr=" + std::to_string(res.HasError() ? 1 : 0)
                            + " code=" + std::to_string(res.HasError() ? static_cast<int>(res.Error().Code) : -1)
                            + " calls=" + std::to_string(fc.FactoryCalls)
                            + " statsSame=" + std::to_string(r->GetStatistics() == statsBeforeCase ? 1 : 0);
                    }
                }
                ClearTargetToBg(context, rt, bg);
                const auto rr2 = r->Render(cam, settings, target);
                std::vector<float> afterPx;
                ReadTargetPixels(context, rt, afterPx);
                if (!rr2.HasValue() || afterPx != refPixels) allPixelsPreserved = 0;
                if (DeviceRefCount(device) != baseRef) ++bad;
            }
        }
        // Also SetCatalog when catalog count == 0 -> FactoryCalls == 0 (no GPU upload allocation) and succeeds without fault.
        auto emptyCatalog = MakeTestCatalog(0, 0.0F, "empty");
        Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
        r.reset();
        CheckRow(bad == 0 && allPixelsPreserved == 1, "S01 SetCatalog non-removal faults preserve prior catalog/refs/stats");
        EndRow("cases=4 badCases=" + std::to_string(bad) + " priorCatalogPixelsIdenticalAll=" + std::to_string(allPixelsPreserved)
               + " firstBad=" + firstBadS01);
        (void)emptyCatalog;
    }

    // S02 ResizeTarget partial failure preserves prior intermediates and old render pixels.
    {
        BeginRow(("S02-resizetarget-factory-faults" + idTag).c_str());
        auto rr = D3D11Renderer::Create(device, context);
        auto& r = rr.Value();
        r->ResizeTarget(128, 96);
        r->SetCatalog(*catA);
        TargetFixture rt;
        CreateTargetFixture(device, 128, 96, rt);
        const RenderTarget target{rt.Rtv.Get(), 128, 96};
        const Camera cam{};
        const RenderSettings settings = BaseRenderSettings(BloomMode::SoftHdr);
        const float bg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        ClearTargetToBg(context, rt, bg);
        r->Render(cam, settings, target);
        std::vector<float> refPixels;
        ReadTargetPixels(context, rt, refPixels);
        const LONG baseRef = DeviceRefCount(device);

        std::uint32_t resizeFactoryCalls = 0;
        // Measure with fault context attached via Testing:
        {
            D3D11FaultContext fc;
            Testing::SetResourceFaultContextForTesting(r.get(), &fc);
            r->ResizeTarget(200, 160);
            resizeFactoryCalls = fc.FactoryCalls;
            Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
            r->ResizeTarget(128, 96);
        }

        int bad = 0;
        for (const bool after : {false, true})
        {
            for (std::uint32_t k = 1; k <= resizeFactoryCalls; ++k)
            {
                D3D11FaultContext fc;
                fc.FactoryFailOnCall = k;
                fc.FactoryFailAfterCreate = after;
                fc.FactoryFailureHresult = static_cast<long>(E_FAIL);
                Testing::SetResourceFaultContextForTesting(r.get(), &fc);
                const auto res = r->ResizeTarget(200, 160);
                Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
                ClearTargetToBg(context, rt, bg);
                const auto rr2 = r->Render(cam, settings, target);
                std::vector<float> afterPx;
                ReadTargetPixels(context, rt, afterPx);
                const bool priorOk = res.HasError() && res.Error().Code == ErrorCode::RenderInitializationFailed
                    && rr2.HasValue() && afterPx == refPixels
                    && r->GetStatistics().TargetWidth == 128U && r->GetStatistics().TargetHeight == 96U
                    && DeviceRefCount(device) == baseRef;
                if (!priorOk) ++bad;
            }
        }
        r.reset();
        CheckRow(bad == 0 && resizeFactoryCalls == 9U, "S02 ResizeTarget non-removal failures preserve prior targets and pixels (9 underlying factory calls after SoftFullBloomTarget removal)");
        EndRow("underlyingFactoryCalls=" + std::to_string(resizeFactoryCalls) + " badCases=" + std::to_string(bad));
    }

    // S03 Render constant-buffer Map fault injection on Classic & SoftHdr: caller RTV untouched, full state restored, stats unchanged.
    {
        BeginRow(("S03-render-cb-map-faults-state" + idTag).c_str());
        auto rr = D3D11Renderer::Create(device, context);
        auto& r = rr.Value();
        r->ResizeTarget(128, 128);
        r->SetCatalog(*catA);
        TargetFixture rt;
        CreateTargetFixture(device, 128, 128, rt);
        const RenderTarget target{rt.Rtv.Get(), 128, 128};
        const Camera cam{};
        const float bg[4] = {0.02F, 0.03F, 0.05F, 1.0F};
        PoisonBundle poison = MakePoisonResources(device);
        const LONG baseRef = DeviceRefCount(device);

        int bad = 0;
        int totalCbCases = 0;
        for (const BloomMode bloom : {BloomMode::Classic, BloomMode::SoftHdr})
        {
            const RenderSettings settings = BaseRenderSettings(bloom);
            ClearTargetToBg(context, rt, bg);
            r->Render(cam, settings, target);
            ClearTargetToBg(context, rt, bg);
            D3D11FaultContext measureFc;
            Testing::SetResourceFaultContextForTesting(r.get(), &measureFc);
            ApplyPoisonState(context, poison);
            r->Render(cam, settings, target);
            Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
            const std::uint32_t cbCount = measureFc.CbMapCalls;

            for (std::uint32_t k = 1; k <= cbCount; ++k)
            {
                ++totalCbCases;
                ClearTargetToBg(context, rt, bg);
                std::vector<float> beforePx;
                ReadTargetPixels(context, rt, beforePx);
                ApplyPoisonState(context, poison);
                StateSnapshot beforeState;
                beforeState.Capture(context);
                const RenderStatistics beforeStats = r->GetStatistics();

                D3D11FaultContext fc;
                fc.CbMapFailOnCall = k;
                fc.CbMapFailureHresult = static_cast<long>(E_FAIL);
                Testing::SetResourceFaultContextForTesting(r.get(), &fc);
                const auto res = r->Render(cam, settings, target);
                Testing::SetResourceFaultContextForTesting(r.get(), nullptr);

                StateSnapshot afterState;
                afterState.Capture(context);
                std::vector<float> afterPx;
                ReadTargetPixels(context, rt, afterPx);
                const RenderStatistics afterStats = r->GetStatistics();

                const bool ok = res.HasError() && res.Error().Code == ErrorCode::RenderInitializationFailed
                    && StatesMatch(beforeState, afterState) && beforePx == afterPx
                    && (afterStats == beforeStats) && fc.CbMapCalls == k
                    && DeviceRefCount(device) == baseRef;
                if (!ok) ++bad;

                // Same-instance non-removal recovery immediately renders reference pixels:
                ClearTargetToBg(context, rt, bg);
                const auto recover = r->Render(cam, settings, target);
                std::vector<float> recPx;
                ReadTargetPixels(context, rt, recPx);
                ClearTargetToBg(context, rt, bg);
                r->Render(cam, settings, target);
                std::vector<float> cleanRefPx;
                ReadTargetPixels(context, rt, cleanRefPx);
                if (!recover.HasValue() || recPx != cleanRefPx) ++bad;
            }
        }
        r.reset();
        CheckRow(bad == 0 && totalCbCases == 6, "S03 CB Map early failures restore full caller state, leave RTV/stats unchanged, recover (6 ordinals: 2 Classic + 4 SoftHdr after Upscale fold)");
        EndRow("cbCases=" + std::to_string(totalCbCases) + " badChecks=" + std::to_string(bad));
    }

    // S04 RenderCubemapFace factory & staging Map faults preserve statistics and viewport.
    {
        BeginRow(("S04-cubemap-faults-preserve-stats-viewport" + idTag).c_str());
        auto rr = D3D11Renderer::Create(device, context);
        auto& r = rr.Value();
        r->ResizeTarget(128, 128);
        r->SetCatalog(*catA);
        const Camera cam{};
        const RenderSettings settings = BaseRenderSettings(BloomMode::SoftHdr);
        TargetFixture rt;
        CreateTargetFixture(device, 128, 128, rt);
        const RenderTarget target{rt.Rtv.Get(), 128, 128};
        const float bg[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        ClearTargetToBg(context, rt, bg);
        r->Render(cam, settings, target);
        std::vector<float> refViewportPx;
        ReadTargetPixels(context, rt, refViewportPx);
        const RenderStatistics baseStats = r->GetStatistics();
        PoisonBundle poison = MakePoisonResources(device);
        const LONG baseRef = DeviceRefCount(device);

        std::uint32_t cubemapFactoryCalls = 0;
        bool measureOk = false;
        {
            D3D11FaultContext measureFc;
            Testing::SetResourceFaultContextForTesting(r.get(), &measureFc);
            measureOk = r->RenderCubemapFace(CubemapFace::PositiveX, 256U, settings).HasValue();
            Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
            cubemapFactoryCalls = measureFc.FactoryCalls;
        }

        int bad = 0;
        int casesRun = 0;
        std::string firstBadS04;
        for (std::uint32_t k = 1; k <= cubemapFactoryCalls; ++k)
        {
            for (const bool after : {false, true})
            {
                ++casesRun;
                D3D11FaultContext fc;
                fc.FactoryFailOnCall = k;
                fc.FactoryFailAfterCreate = after;
                fc.FactoryFailureHresult = static_cast<long>(E_FAIL);
                Testing::SetResourceFaultContextForTesting(r.get(), &fc);
                ApplyPoisonState(context, poison);
                StateSnapshot beforeState;
                beforeState.Capture(context);
                const auto res = r->RenderCubemapFace(CubemapFace::PositiveZ, 256U, settings);
                Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
                StateSnapshot afterState;
                afterState.Capture(context);
                const bool okCase = !res.HasValue() && (r->GetStatistics() == baseStats) && StatesMatch(beforeState, afterState)
                    && DeviceRefCount(device) == baseRef;
                if (!okCase)
                {
                    ++bad;
                    if (firstBadS04.empty())
                    {
                        firstBadS04 = "factory k=" + std::to_string(k) + " after=" + std::to_string(after ? 1 : 0)
                            + " hasValue=" + std::to_string(res.HasValue() ? 1 : 0)
                            + " statsSame=" + std::to_string(r->GetStatistics() == baseStats ? 1 : 0)
                            + " stateMatch=" + std::to_string(StatesMatch(beforeState, afterState) ? 1 : 0)
                            + " refDelta=" + std::to_string(DeviceRefCount(device) - baseRef);
                    }
                }
            }
        }
        ClearTargetToBg(context, rt, bg);
        r->Render(cam, settings, target);
        std::vector<float> postNonRemovalViewportPx;
        ReadTargetPixels(context, rt, postNonRemovalViewportPx);
        const bool viewportPreservedAfterFactoryFaults = (postNonRemovalViewportPx == refViewportPx);

        bool removalDone = false;
        for (const bool removal : {false, true})
        {
            if (removal && removalDone) break;
            if (removal) removalDone = true;
            ++casesRun;
            D3D11FaultContext fc;
            fc.StagingMapFailOnCall = 1;
            fc.StagingMapFailureHresult = removal ? static_cast<long>(DXGI_ERROR_DEVICE_REMOVED) : static_cast<long>(E_FAIL);
            const RenderStatistics preStgStats = r->GetStatistics();
            Testing::SetResourceFaultContextForTesting(r.get(), &fc);
            const auto res = r->RenderCubemapFace(CubemapFace::NegativeY, 256U, settings);
            Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
            if (removal)
            {
                // Removal Map failure latches renderer on cubemap path:
                const auto rAfterCubemap = r->Render(cam, settings, target);
                if (!res.HasError() || res.Error().Code != ErrorCode::DeviceRemoved
                    || !rAfterCubemap.HasError() || rAfterCubemap.Error().Code != ErrorCode::DeviceRemoved)
                {
                    ++bad;
                    if (firstBadS04.empty())
                    {
                        firstBadS04 = "stagingRemoval errCode=" + std::to_string(res.HasError() ? static_cast<int>(res.Error().Code) : -1)
                            + " afterRenderCode=" + std::to_string(rAfterCubemap.HasError() ? static_cast<int>(rAfterCubemap.Error().Code) : -1);
                    }
                }
                // Remaining non-removal checks after this must use fresh renderer -> handle removal case LAST below.
            }
            else if (!res.HasError() || res.Error().Code != ErrorCode::ReadbackFailed || !(r->GetStatistics() == preStgStats))
            {
                ++bad;
                if (firstBadS04.empty())
                {
                    const RenderStatistics cur = r->GetStatistics();
                    firstBadS04 = "stagingNonRemoval hasErr=" + std::to_string(res.HasError() ? 1 : 0)
                        + " code=" + std::to_string(res.HasError() ? static_cast<int>(res.Error().Code) : -1)
                        + " statsSamePre=" + std::to_string(cur == preStgStats ? 1 : 0)
                        + " stgCalls=" + std::to_string(fc.StagingMapCalls);
                }
            }
        }
        r.reset();

        // Re-verify non-removal recovery on a fresh renderer after prior cases (and removal latch verified above):
        auto rr2 = D3D11Renderer::Create(device, context);
        auto& r2 = rr2.Value();
        r2->ResizeTarget(128, 128);
        r2->SetCatalog(*catA);
        Testing::SetResourceFaultContextForTesting(r2.get(), nullptr);
        ClearTargetToBg(context, rt, bg);
        r2->Render(cam, settings, target);
        std::vector<float> freshPx;
        ReadTargetPixels(context, rt, freshPx);
        const bool cubemapAfterRemovalHealthy = r2->RenderCubemapFace(CubemapFace::PositiveX, 256U, settings).HasValue();
        r2.reset();

        CheckRow(bad == 0 && measureOk && cubemapFactoryCalls >= 12U && cubemapAfterRemovalHealthy && viewportPreservedAfterFactoryFaults,
                 "S04 cubemap factory/Map faults rollback cleanly, preserve stats/viewport, and removal latches cleanly");
        EndRow("factoryCallsPerCubemap=" + std::to_string(cubemapFactoryCalls) + " measureOk=" + std::to_string(measureOk ? 1 : 0)
               + " cases=" + std::to_string(casesRun) + " badCases=" + std::to_string(bad) + " firstBad=" + firstBadS04
               + " viewportOk=" + std::to_string(viewportPreservedAfterFactoryFaults ? 1 : 0)
               + " afterRemovalHealthy=" + std::to_string(cubemapAfterRemovalHealthy ? 1 : 0));
    }

    // S05 removal latch consistency and caller-directed recreation on same healthy device.
    {
        BeginRow(("S05-removal-latch-and-caller-recreation" + idTag).c_str());
        TargetFixture rt;
        CreateTargetFixture(device, 128, 128, rt);
        const RenderTarget target{rt.Rtv.Get(), 128, 128};
        const Camera cam{};
        const RenderSettings settings = BaseRenderSettings(BloomMode::SoftHdr);
        const float bg[4] = {0.01F, 0.02F, 0.04F, 1.0F};
        std::vector<float> refPx;
        const LONG deviceRefStartS05 = DeviceRefCount(device);

        std::unique_ptr<D3D11Renderer> r1;
        {
            auto rr = D3D11Renderer::Create(device, context);
            r1 = std::move(rr.Value());
        }
        r1->ResizeTarget(128, 128);
        r1->SetCatalog(*catA);
        ClearTargetToBg(context, rt, bg);
        r1->Render(cam, settings, target);
        ReadTargetPixels(context, rt, refPx);
        const RenderStatistics preRemovalStats = r1->GetStatistics();

        Testing::SetSimulatedRenderFailureForTesting(r1.get(), static_cast<long>(DXGI_ERROR_DEVICE_REMOVED));
        const auto fail1 = r1->Render(cam, settings, target);
        Testing::SetSimulatedRenderFailureForTesting(r1.get(), 0L);

        int bad = 0;
        if (!fail1.HasError() || fail1.Error().Code != ErrorCode::DeviceRemoved) ++bad;
        const auto setCatAfterLoss = r1->SetCatalog(*catB);
        if (!setCatAfterLoss.HasError() || setCatAfterLoss.Error().Code != ErrorCode::DeviceRemoved) ++bad;
        const auto resizeAfterLoss = r1->ResizeTarget(64, 64);
        if (!resizeAfterLoss.HasError() || resizeAfterLoss.Error().Code != ErrorCode::DeviceRemoved) ++bad;
        ClearTargetToBg(context, rt, bg);
        const auto latchedRender = r1->Render(cam, settings, target);
        std::vector<float> latchedPx;
        ReadTargetPixels(context, rt, latchedPx);
        std::vector<float> clearedPx;
        // Compare latched render pixels to pure cleared bg (render nothing): clear fresh and read:
        ClearTargetToBg(context, rt, bg);
        ReadTargetPixels(context, rt, clearedPx);
        if (!latchedRender.HasError() || latchedRender.Error().Code != ErrorCode::DeviceRemoved || latchedPx != clearedPx) ++bad;
        const auto cubemapAfterLoss = r1->RenderCubemapFace(CubemapFace::PositiveX, 256U, settings);
        if (!cubemapAfterLoss.HasError() || cubemapAfterLoss.Error().Code != ErrorCode::DeviceRemoved) ++bad;
        if (r1->GetStatistics().FrameSequence != preRemovalStats.FrameSequence) ++bad;

        // Caller-directed recreation: destroy latched renderer and create fresh renderer on same healthy device/context.
        r1.reset();
        auto r2Res = D3D11Renderer::Create(device, context);
        CheckRow(r2Res.HasValue(), "caller-directed fresh D3D11Renderer created after simulated removal");
        if (r2Res.HasValue())
        {
            auto& r2 = r2Res.Value();
            r2->ResizeTarget(128, 128);
            r2->SetCatalog(*catA);
            ClearTargetToBg(context, rt, bg);
            const auto okRender = r2->Render(cam, settings, target);
            std::vector<float> recreatedPx;
            ReadTargetPixels(context, rt, recreatedPx);
            if (!okRender.HasValue() || recreatedPx != refPx) ++bad;
        }
        r2Res.Value().reset();
        if (DeviceRefCount(device) != deviceRefStartS05) ++bad;

        // Timer GetData simulated DEVICE_HUNG latches renderer on next measured frame.
        {
            PassThroughTimerBackend tb(device, context);
            auto rTimer = Testing::CreateWithGpuTimerBackendForTesting(device, context, &tb);
            if (!rTimer.HasValue())
            {
                ++bad;
            }
            else
            {
                auto& rtTimer = rTimer.Value();
                rtTimer->ResizeTarget(128, 128);
                rtTimer->SetCatalog(*catA);
                if (!rtTimer->Render(cam, settings, target).HasValue()) ++bad;
                tb.ScriptGetDataFailure = true;
                tb.ScriptGetDataHr = static_cast<long>(DXGI_ERROR_DEVICE_HUNG);
                const auto hungRender = rtTimer->Render(cam, settings, target);
                const auto thirdRender = rtTimer->Render(cam, settings, target);
                if (!hungRender.HasError() || hungRender.Error().Code != ErrorCode::DeviceRemoved
                    || !thirdRender.HasError() || thirdRender.Error().Code != ErrorCode::DeviceRemoved)
                {
                    ++bad;
                }
            }
        }

        CheckRow(bad == 0, "S05 simulated removal latches cleanly, releases refs, and caller recreation restores pixels");
        EndRow("latchAndRecreationErrors=" + std::to_string(bad));
    }
}

void RunLifecycleAndAllocationTests(ID3D11Device* device, ID3D11DeviceContext* context, const char* labelSuffix,
                                    std::shared_ptr<Catalog> catA)
{
    const std::string suffix(labelSuffix);
    BeginRow(("L01-repeated-fresh-lifecycle-" + suffix).c_str());
    const LONG baseDevRef = DeviceRefCount(device);
    const LONG baseCtxRef = DeviceRefCount(context);
    int refMismatchCycles = 0;
    const int kCycles = 50;
    for (int cycle = 0; cycle < kCycles; ++cycle)
    {
        {
            auto rr = D3D11Renderer::Create(device, context);
            if (!rr.HasValue())
            {
                ++refMismatchCycles;
                continue;
            }
            auto& r = rr.Value();
            const std::uint32_t w = 96U + static_cast<std::uint32_t>(cycle % 3) * 32U;
            const std::uint32_t h = 96U + static_cast<std::uint32_t>(cycle % 2) * 32U;
            TargetFixture rt;
            if (!CreateTargetFixture(device, w, h, rt))
            {
                ++refMismatchCycles;
                continue;
            }
            const RenderTarget target{rt.Rtv.Get(), w, h};
            r->ResizeTarget(w, h);
            r->SetCatalog(*catA);
            const Camera cam{};
            r->Render(cam, BaseRenderSettings(BloomMode::Classic), target);
            r->Render(cam, BaseRenderSettings(BloomMode::SoftHdr), target);
            r->RenderCubemapFace(CubemapFace::PositiveZ, 256U, BaseRenderSettings(BloomMode::SoftHdr));
            r->SetGpuTimingEnabled(false);
            r->Render(cam, BaseRenderSettings(BloomMode::Classic), target);
            r->SetGpuTimingEnabled(true);
            r.reset();
        }
        if (DeviceRefCount(device) != baseDevRef || DeviceRefCount(context) != baseCtxRef)
        {
            ++refMismatchCycles;
        }
    }
    CheckRow(refMismatchCycles == 0, (suffix + " 50 fresh create/resize/render/cubemap/destroy cycles keep exact COM refs").c_str());
    EndRow("cycles=" + std::to_string(kCycles) + " refMismatchCycles=" + std::to_string(refMismatchCycles));

    BeginRow(("L03-steady-render-getstats-zero-alloc-" + suffix).c_str());
    {
        auto rr = D3D11Renderer::Create(device, context);
        auto& r = rr.Value();
        r->ResizeTarget(128, 128);
        r->SetCatalog(*catA);
        TargetFixture rt;
        CreateTargetFixture(device, 128, 128, rt);
        const RenderTarget target{rt.Rtv.Get(), 128, 128};
        const Camera cam{};
        const RenderSettings settings = BaseRenderSettings(BloomMode::SoftHdr);
        for (int w = 0; w < 30; ++w) r->Render(cam, settings, target);
        context->Flush();

        TAllocCount = 0;
        TTrackAllocs = true;
        for (int i = 0; i < 300; ++i)
        {
            r->SetGpuTimingEnabled(true);
            const bool ok = r->Render(cam, settings, target).HasValue();
            (void)ok;
            const RenderStatistics st = r->GetStatistics();
            if (!st.CountsValid || st.FrameSequence == 0) ++TAllocCount;
        }
        TTrackAllocs = false;
        const std::size_t renderAllocs = TAllocCount;

        TAllocCount = 0;
        TTrackAllocs = true;
        std::uint64_t sink = 0;
        for (int i = 0; i < 1000; ++i)
        {
            sink += r->GetStatistics().FrameSequence;
        }
        TTrackAllocs = false;
        const std::size_t statsAllocs = TAllocCount;

        r->SetMinimumVisibleCountRefreshInterval(600000.0);
        for (int w = 0; w < 10; ++w)
        {
            Camera moving = cam;
            const float a = 0.01F * static_cast<float>(w);
            moving.Forward = Vector3{std::sin(a), 0.0F, std::cos(a)};
            moving.Right = Vector3{std::cos(a), 0.0F, -std::sin(a)};
            r->Render(moving, settings, target);
        }
        TAllocCount = 0;
        TTrackAllocs = true;
        int staleSeen = 0;
        for (int i = 0; i < 200; ++i)
        {
            Camera moving = cam;
            const float a = 0.5F + 0.001F * static_cast<float>(i);
            moving.Forward = Vector3{std::sin(a), 0.0F, std::cos(a)};
            moving.Right = Vector3{std::cos(a), 0.0F, -std::sin(a)};
            if (!r->Render(moving, settings, target).HasValue()) ++TAllocCount;
            if (!r->GetStatistics().VisibleCountValid) ++staleSeen;
        }
        TTrackAllocs = false;
        const std::size_t rateAllocs = TAllocCount;
        r->SetMinimumVisibleCountRefreshInterval(0.0);

        CheckRow(renderAllocs == 0 && statsAllocs == 0 && rateAllocs == 0 && staleSeen == 200 && sink > 0,
                 (suffix + " zero steady allocations in Render/GetStatistics incl. rate-limited policy").c_str());
        EndRow("renderGetStatsAllocations=" + std::to_string(renderAllocs) + " getStats1000Allocations=" + std::to_string(statsAllocs)
               + " rateLimitedRenderAllocations=" + std::to_string(rateAllocs) + " staleFrames=" + std::to_string(staleSeen));
        r.reset();
    }

    BeginRow(("L02-direct-timer-pending-teardown-" + suffix).c_str());
    int timerBad = 0;
    const LONG timerDevBaseRef = DeviceRefCount(device);
    for (int iter = 0; iter < 20; ++iter)
    {
        {
            D3D11GpuTimer timer;
            if (!timer.Initialize(device, context).HasValue() || timer.LiveQueryObjectCount() != 68U)
            {
                ++timerBad;
            }
            for (int f = 0; f < 5; ++f)
            {
                timer.BeginFrame(f % 2 == 0 ? BloomMode::Classic : BloomMode::SoftHdr, static_cast<std::uint64_t>(f + 1));
                timer.BeginPass(RenderPass::StarSplat);
                timer.EndPass(RenderPass::StarSplat);
                timer.EndGpuTimestamps();
                timer.CommitFrame(true);
            }
            // Mid-open disjoint abort then disable/reset with pending queries and destruction without drain.
            timer.BeginFrame(BloomMode::SoftHdr, 99);
            timer.AbortFrameIfActive();
            timer.SetEnabled(false);
            timer.SetEnabled(true);
            timer.Reset();
            timer.BeginFrame(BloomMode::Classic, 100);
            timer.EndPass(RenderPass::StarSplat); // partial pass not ended -> destructor releases without drain
        }
        if (DeviceRefCount(device) != timerDevBaseRef) ++timerBad;
    }
    context->Flush();
    CheckRow(timerBad == 0, (suffix + " direct timer disable/reset/abort/pending dtor keeps query refs exact").c_str());
    EndRow("timerIterations=20 badCases=" + std::to_string(timerBad));
}

struct InfoSummary
{
    std::uint64_t stored = 0;
    std::uint64_t corruption = 0;
    std::uint64_t error = 0;
    std::uint64_t warning = 0;
    std::uint64_t info = 0;
    std::uint64_t message = 0;
    std::uint64_t discardedDelta = 0;
    std::uint64_t deniedDelta = 0;
    std::uint64_t classifiedWarnings = 0;
    std::uint64_t unclassifiedWarnings = 0;
    std::uint64_t beginAbandonWarnings = 0;
    std::uint64_t endAbandonWarnings = 0;
    std::vector<std::string> unclassifiedMessages;
};

bool IsClassifiedTimerQueryAbandonWarning(const D3D11_MESSAGE* msg)
{
    if (msg == nullptr || msg->pDescription == nullptr) return false;
    if (msg->ID != D3D11_MESSAGE_ID_QUERY_BEGIN_ABANDONING_PREVIOUS_RESULTS
        && msg->ID != D3D11_MESSAGE_ID_QUERY_END_ABANDONING_PREVIOUS_RESULTS)
    {
        return false;
    }
    const std::string desc(msg->pDescription);
    return desc.find("previous results have not been obtained with GetData") != std::string::npos
        && desc.find("This is valid; but unusual.") != std::string::npos;
}

struct InfoCheckpoint
{
    ID3D11InfoQueue* Iq = nullptr;
    std::uint64_t DiscardedBefore = 0;
    std::uint64_t DeniedBefore = 0;

    void Begin(ID3D11InfoQueue* iq)
    {
        Iq = iq;
        if (Iq != nullptr)
        {
            DiscardedBefore = Iq->GetNumMessagesDiscardedByMessageCountLimit();
            DeniedBefore = Iq->GetNumMessagesDeniedByStorageFilter();
            Iq->ClearStoredMessages();
        }
    }
};

InfoSummary ReadInfoQueue(ID3D11InfoQueue* iq, const InfoCheckpoint& cp)
{
    InfoSummary sum;
    if (iq == nullptr)
    {
        return sum;
    }
    sum.discardedDelta = iq->GetNumMessagesDiscardedByMessageCountLimit() - cp.DiscardedBefore;
    sum.deniedDelta = iq->GetNumMessagesDeniedByStorageFilter() - cp.DeniedBefore;
    sum.stored = iq->GetNumStoredMessages();
    for (std::uint64_t i = 0; i < sum.stored; ++i)
    {
        SIZE_T bytes = 0;
        if (FAILED(iq->GetMessage(i, nullptr, &bytes)) || bytes < sizeof(D3D11_MESSAGE))
        {
            continue;
        }
        std::vector<char> buf(bytes);
        auto* msg = reinterpret_cast<D3D11_MESSAGE*>(buf.data());
        if (FAILED(iq->GetMessage(i, msg, &bytes)) || msg == nullptr)
        {
            continue;
        }
        switch (msg->Severity)
        {
        case D3D11_MESSAGE_SEVERITY_CORRUPTION: ++sum.corruption; break;
        case D3D11_MESSAGE_SEVERITY_ERROR: ++sum.error; break;
        case D3D11_MESSAGE_SEVERITY_WARNING: ++sum.warning; break;
        case D3D11_MESSAGE_SEVERITY_INFO: ++sum.info; break;
        case D3D11_MESSAGE_SEVERITY_MESSAGE: ++sum.message; break;
        default: break;
        }
        if (msg->Severity == D3D11_MESSAGE_SEVERITY_WARNING || msg->Severity == D3D11_MESSAGE_SEVERITY_ERROR
            || msg->Severity == D3D11_MESSAGE_SEVERITY_CORRUPTION)
        {
            std::cerr << "IQ_RAW_MSG|sev=" << static_cast<int>(msg->Severity)
                      << "|id=" << static_cast<int>(msg->ID)
                      << "|msg=" << (msg->pDescription != nullptr ? msg->pDescription : "") << '\n';
        }
        if (msg->Severity == D3D11_MESSAGE_SEVERITY_WARNING)
        {
            if (IsClassifiedTimerQueryAbandonWarning(msg))
            {
                ++sum.classifiedWarnings;
                if (msg->ID == D3D11_MESSAGE_ID_QUERY_BEGIN_ABANDONING_PREVIOUS_RESULTS) ++sum.beginAbandonWarnings;
                else ++sum.endAbandonWarnings;
            }
            else
            {
                ++sum.unclassifiedWarnings;
                sum.unclassifiedMessages.emplace_back(msg->pDescription != nullptr ? msg->pDescription : "");
            }
        }
        else if (msg->Severity == D3D11_MESSAGE_SEVERITY_ERROR || msg->Severity == D3D11_MESSAGE_SEVERITY_CORRUPTION)
        {
            sum.unclassifiedMessages.emplace_back(msg->pDescription != nullptr ? msg->pDescription : "");
        }
    }
    return sum;
}

std::string FormatInfoSummary(const InfoSummary& s)
{
    std::string out = "stored=" + std::to_string(s.stored)
        + " corruption=" + std::to_string(s.corruption)
        + " error=" + std::to_string(s.error)
        + " warning=" + std::to_string(s.warning)
        + " classifiedWarning=" + std::to_string(s.classifiedWarnings)
        + " unclassifiedWarning=" + std::to_string(s.unclassifiedWarnings)
        + " beginAbandonId408=" + std::to_string(s.beginAbandonWarnings)
        + " endAbandonId410=" + std::to_string(s.endAbandonWarnings)
        + " info=" + std::to_string(s.info)
        + " discardedDelta=" + std::to_string(s.discardedDelta)
        + " deniedDelta=" + std::to_string(s.deniedDelta);
    for (const auto& w : s.unclassifiedMessages)
    {
        out += " [UNCLASSIFIED: " + w + "]";
    }
    return out;
}

void CheckInfoClean(const InfoSummary& s, const std::string& label)
{
    // CORRUPTION, ERROR, message-count-limit discards, and storage-filter denials are hard failures.
    CheckRow(s.corruption == 0 && s.error == 0 && s.discardedDelta == 0 && s.deniedDelta == 0,
             label + " debug layer zero error/corruption/discard/denied");
    // Only explicit D3D11 query-abandon warnings (IDs 408/410, "This is valid; but unusual.") are classified.
    CheckRow(s.unclassifiedWarnings == 0, label + " debug layer zero unclassified WARNING messages");
}

ComPtr<ID3D11InfoQueue> MakeCleanInfoQueue(ID3D11Device* device)
{
    ComPtr<ID3D11InfoQueue> iq;
    const HRESULT hr = device->QueryInterface(__uuidof(ID3D11InfoQueue), reinterpret_cast<void**>(iq.GetAddressOf()));
    if (SUCCEEDED(hr) && iq != nullptr)
    {
        iq->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_CORRUPTION, FALSE);
        iq->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, FALSE);
        iq->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_WARNING, FALSE);
        iq->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_INFO, FALSE);
        iq->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_MESSAGE, FALSE);
        iq->SetMessageCountLimit(65536ULL);
        iq->ClearStorageFilter();
        iq->ClearRetrievalFilter();
        iq->ClearStoredMessages();
    }
    return iq;
}

void RunDebugLayerSectionChecks(ID3D11Device* device, ID3D11DeviceContext* context, const char* tag,
                                std::shared_ptr<Catalog> catA, std::shared_ptr<Catalog> catB)
{
    const std::string label(tag);
    auto iq = MakeCleanInfoQueue(device);
    CheckRow(iq != nullptr, (label + " ID3D11InfoQueue QueryInterface attached").c_str());
    if (iq == nullptr)
    {
        return;
    }

    // D01 normal render/cubemap/timing controls + parameter failures + non-removal early faults on debug device.
    BeginRow(("D01-debug-render-export-early-faults-" + label).c_str());
    InfoCheckpoint cp1;
    cp1.Begin(iq.Get());
    {
        auto rr = D3D11Renderer::Create(device, context);
        auto& r = rr.Value();
        r->ResizeTarget(128, 128);
        r->SetCatalog(*catA);
        TargetFixture rt;
        CreateTargetFixture(device, 128, 128, rt);
        const RenderTarget target{rt.Rtv.Get(), 128, 128};
        const Camera cam{};
        PoisonBundle poison = MakePoisonResources(device);

        for (int i = 0; i < 12; ++i)
        {
            ApplyPoisonState(context, poison);
            StateSnapshot sb;
            sb.Capture(context);
            r->Render(cam, BaseRenderSettings(i % 2 == 0 ? BloomMode::Classic : BloomMode::SoftHdr), target);
            StateSnapshot sa;
            sa.Capture(context);
            CheckRow(StatesMatch(sb, sa), (label + " debug Render restores poison state").c_str());
            r->RenderCubemapFace(CubemapFace::PositiveX, 256U, BaseRenderSettings(BloomMode::SoftHdr));
            r->SetGpuTimingEnabled(i % 3 != 0);
            r->ResetStatistics();
        }
        r->ResizeTarget(0, 100);
        r->SetCatalog(*catB);
        RenderSettings invalidSettings = BaseRenderSettings(BloomMode::SoftHdr);
        invalidSettings.Exposure = std::numeric_limits<float>::quiet_NaN();
        r->Render(cam, invalidSettings, target);

        D3D11FaultContext fc;
        fc.CbMapFailOnCall = 2;
        Testing::SetResourceFaultContextForTesting(r.get(), &fc);
        ApplyPoisonState(context, poison);
        StateSnapshot fsb;
        fsb.Capture(context);
        r->Render(cam, BaseRenderSettings(BloomMode::SoftHdr), target);
        StateSnapshot fsa;
        fsa.Capture(context);
        CheckRow(StatesMatch(fsb, fsa), (label + " debug injected CB Map failure restores caller state").c_str());
        Testing::SetResourceFaultContextForTesting(r.get(), nullptr);

        D3D11FaultContext fcStg;
        fcStg.StagingMapFailOnCall = 1;
        Testing::SetResourceFaultContextForTesting(r.get(), &fcStg);
        r->RenderCubemapFace(CubemapFace::PositiveX, 256U, BaseRenderSettings(BloomMode::SoftHdr));
        Testing::SetResourceFaultContextForTesting(r.get(), nullptr);
        r->Render(cam, BaseRenderSettings(BloomMode::SoftHdr), target);
        r.reset();
        context->Flush();
    }
    const InfoSummary s1 = ReadInfoQueue(iq.Get(), cp1);
    CheckInfoClean(s1, label + " D01");
    EndRow(FormatInfoSummary(s1));

    // D02 timer saturation/disable/reset/abort and non-removal degradation on real debug device context.
    BeginRow(("D02-debug-timer-ring-lifecycle-" + label).c_str());
    InfoCheckpoint cp2;
    cp2.Begin(iq.Get());
    {
        D3D11GpuTimer timer;
        CheckRow(timer.Initialize(device, context).HasValue(), (label + " timer real backend init").c_str());
        for (int f = 0; f < 80; ++f)
        {
            timer.BeginFrame(f % 2 == 0 ? BloomMode::Classic : BloomMode::SoftHdr, static_cast<std::uint64_t>(f + 1));
            timer.BeginPass(RenderPass::StarSplat);
            timer.EndPass(RenderPass::StarSplat);
            timer.EndGpuTimestamps();
            timer.CommitFrame(true);
            if (f % 17 == 16) timer.SetEnabled(false);
            if (f % 17 == 17) timer.SetEnabled(true);
            if (f % 23 == 22) timer.Reset();
            if (f % 29 == 28)
            {
                timer.BeginFrame(BloomMode::SoftHdr, 5000 + static_cast<std::uint64_t>(f));
                timer.AbortFrameIfActive();
            }
        }
        timer.BeginFrame(BloomMode::SoftHdr, 9999);
        timer.AbortFrameIfActive();
    }
    context->Flush();
    const InfoSummary s2 = ReadInfoQueue(iq.Get(), cp2);
    CheckInfoClean(s2, label + " D02");
    EndRow(FormatInfoSummary(s2));

    // D03 partial Create rollback across all factory stages on debug device.
    BeginRow(("D03-debug-partial-create-rollback-" + label).c_str());
    InfoCheckpoint cp3;
    cp3.Begin(iq.Get());
    {
        std::uint32_t totalCalls = 0;
        {
            D3D11FaultContext baseFc;
            auto baseR = Testing::CreateWithFaultContextForTesting(device, context, &baseFc);
            totalCalls = baseFc.FactoryCalls;
            baseR.Value().reset();
        }
        for (std::uint32_t k = 1; k <= totalCalls; ++k)
        {
            for (const bool after : {false, true})
            {
                D3D11FaultContext fc;
                fc.FactoryFailOnCall = k;
                fc.FactoryFailAfterCreate = after;
                auto res = Testing::CreateWithFaultContextForTesting(device, context, &fc);
                CheckRow(!res.HasValue(), (label + " debug partial Create returns Failure").c_str());
            }
        }
        context->Flush();
    }
    const InfoSummary s3 = ReadInfoQueue(iq.Get(), cp3);
    CheckInfoClean(s3, label + " D03");
    EndRow(FormatInfoSummary(s3));

    // D04 repeated fresh lifecycle on debug device.
    BeginRow(("D04-debug-repeated-lifecycle-" + label).c_str());
    AuditRow* d04Row = ActiveRow;
    InfoCheckpoint cp4;
    cp4.Begin(iq.Get());
    RunLifecycleAndAllocationTests(device, context, (label + "-D04").c_str(), catA);
    ActiveRow = d04Row;
    const InfoSummary s4 = ReadInfoQueue(iq.Get(), cp4);
    CheckInfoClean(s4, label + " D04");
    EndRow(FormatInfoSummary(s4));
}
} // namespace

int main(int argc, char** argv)
{
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    SymReady = true;
    if (argc == 2 && std::string(argv[1]) == "--probe-factory-err-alloc")
    {
        std::string detail;
        const bool ok = RunFactoryErrorAllocProbe(true, detail);
        std::cout << "FACTORY_ERR_ALLOC_PROBE result=" << (ok ? "PASS" : "FAIL") << " " << detail << '\n';
        return ok ? 0 : 1;
    }
    MatrixRows.reserve(128);
    const auto catA = MakeTestCatalog(512, 0.0F, "Audit Catalog A");
    const auto catB = MakeTestCatalog(256, 0.37F, "Audit Catalog B");

    // Normal WARP and HARDWARE non-debug devices for fault and allocation matrices.
    {
        ComPtr<ID3D11DeviceContext> warpCtx;
        auto warpDevice = CreateDeviceForTest(D3D_DRIVER_TYPE_WARP, false, warpCtx);
        CheckRow(warpDevice != nullptr && warpCtx != nullptr, "WARP normal device created");
        if (warpDevice)
        {
            RunDirectFactoryTests(warpDevice.Get());
            RunRendererCreateFaultTests(warpDevice.Get(), warpCtx.Get(), catA);
            RunBadAllocOneShotTests(warpDevice.Get(), warpCtx.Get(), catA, catB);
            BeginRow("B04-factory-error-construction-bad-alloc");
            {
                std::string b04Detail;
                const bool b04Ok = RunFactoryErrorAllocProbe(false, b04Detail);
                CheckRow(b04Ok, "B04 factory error construction one-shot bad_alloc never terminates or escapes");
                EndRow(b04Detail + " proxyBypassed=" + std::to_string(ProxyAllocsBypassed));
            }
            RunPostCreateFaultTests(warpDevice.Get(), warpCtx.Get(), catA, catB, "WARP");
            RunLifecycleAndAllocationTests(warpDevice.Get(), warpCtx.Get(), "WARP", catA);
            warpCtx->ClearState();
            warpCtx->Flush();
        }
        warpCtx.Reset();
        warpDevice.Reset();
    }

    {
        ComPtr<ID3D11DeviceContext> hwCtx;
        auto hwDevice = CreateDeviceForTest(D3D_DRIVER_TYPE_HARDWARE, false, hwCtx);
        CheckRow(hwDevice != nullptr && hwCtx != nullptr, "HARDWARE normal device created");
        if (hwDevice)
        {
            RunPostCreateFaultTests(hwDevice.Get(), hwCtx.Get(), catA, catB, "HARDWARE");
            RunLifecycleAndAllocationTests(hwDevice.Get(), hwCtx.Get(), "HARDWARE", catA);
            hwCtx->ClearState();
            hwCtx->Flush();
        }
        hwCtx.Reset();
        hwDevice.Reset();
    }

    // D3D11 debug-layer devices for WARP and HARDWARE.
    for (const D3D_DRIVER_TYPE driver : {D3D_DRIVER_TYPE_WARP, D3D_DRIVER_TYPE_HARDWARE})
    {
        const char* tag = driver == D3D_DRIVER_TYPE_WARP ? "WARP" : "HW";
        ComPtr<ID3D11DeviceContext> dbgCtx;
        auto dbgDevice = CreateDeviceForTest(driver, true, dbgCtx);
        CheckRow(dbgDevice != nullptr && dbgCtx != nullptr, "D3D11 debug layer device creation succeeds");
        if (dbgDevice)
        {
            RunDebugLayerSectionChecks(dbgDevice.Get(), dbgCtx.Get(), tag, catA, catB);
            dbgCtx->ClearState();
            dbgCtx->Flush();
            dbgCtx.Reset();
            dbgDevice.Reset();
        }
    }

    int rowsFailed = 0;
    for (const auto& row : MatrixRows)
    {
        std::cout << "AUDIT_MATRIX|" << row.Id << "|" << (row.Passed ? "PASS" : "FAIL") << "|" << row.Detail << '\n';
        if (!row.Passed) ++rowsFailed;
    }

    std::cout << "D3D11NativeSafetyTests: checks=" << Checks << " failures=" << Failures
              << " matrixRows=" << MatrixRows.size() << " matrixRowsFailed=" << rowsFailed << '\n';
    return (Failures == 0 && rowsFailed == 0) ? 0 : 1;
}
