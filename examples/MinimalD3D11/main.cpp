#include <TheStars/D3D11/D3D11Renderer.h>
#include <TheStars/D3D11/RenderStatistics.h>
#include <TheStars/D3D11/RenderTarget.h>

#include <TheStars/Core/Camera.h>
#include <TheStars/Core/Catalog.h>
#include <TheStars/Core/Error.h>
#include <TheStars/Core/RenderSettings.h>
#include <TheStars/Core/Result.h>
#include <TheStars/Core/StarRecord.h>

// File-loading adapter dependencies from source Infrastructure (not renderer API).
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr std::uint32_t kRenderWidth = 1920;
constexpr std::uint32_t kRenderHeight = 1080;
constexpr float kNonBackgroundThreshold = 1e-4F;

int FailExit(const std::string& message, int exitCode = 1)
{
    std::cerr << "TheStarsMinimalD3D11 error: " << message << '\n';
    return exitCode;
}

void PrintResultError(const std::string& context, const TheStars::Error& error)
{
    std::cerr << context << " failed [code=" << static_cast<std::uint32_t>(error.Code)
              << "]: " << error.Message;
    if (error.Field.has_value())
    {
        std::cerr << " [field=" << *error.Field << ']';
    }
    if (error.Path.has_value())
    {
        std::cerr << " [path=" << error.Path->string() << ']';
    }
    if (error.PlatformCode.has_value())
    {
        std::cerr << " [platformCode=" << *error.PlatformCode << ']';
    }
    std::cerr << '\n';
}

// Example file-loading adapter: isolates source repository/Filesystem types from renderer code.
struct CatalogFileLoader
{
    TheStars::Result<TheStars::Catalog> Load(const std::filesystem::path& path) const
    {
        TheStars::WindowsFileSystem fileSystem;
        TheStars::StrcCatalogRepository repository(fileSystem);
        return repository.Load(path);
    }
};

struct ExpectedAssetRule
{
    const char* FileName;
    std::size_t ExpectedStars;
    std::uint32_t ExpectedHeroes;
};

std::optional<ExpectedAssetRule> FindExpectedRule(const std::filesystem::path& inputPath)
{
    const std::string name = inputPath.filename().string();
    static const std::array<ExpectedAssetRule, 3> rules{{
        {"RealSky.bin", 109400, 492},
        {"hyg_v42_tycho2_250k.bin", 250000, 492},
        {"hyg_v42_tycho2_400k.bin", 400000, 492},
    }};
    for (const ExpectedAssetRule& rule : rules)
    {
        if (name == rule.FileName)
        {
            return rule;
        }
    }
    return std::nullopt;
}

struct CallerStateSnapshot
{
    std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, 2> Rtvs;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> Dsv;
    Microsoft::WRL::ComPtr<ID3D11BlendState> Blend;
    std::array<float, 4> Factor{};
    UINT Mask = 0;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> Depth;
    UINT StencilRef = 0;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> Raster;
    std::array<D3D11_VIEWPORT, 4> Viewports{};
    UINT ViewportCount = 0;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> Vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> Ps;
    Microsoft::WRL::ComPtr<ID3D11Buffer> VsCb0;
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 4> VsSrvs;
    D3D11_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> Layout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> Vb0;
    UINT VbStride = 0;
    UINT VbOffset = 0;

    void Capture(ID3D11DeviceContext* context)
    {
        ID3D11RenderTargetView* rtvs[2] = {};
        ID3D11DepthStencilView* dsv = nullptr;
        context->OMGetRenderTargets(2, rtvs, &dsv);
        for (std::size_t i = 0; i < Rtvs.size(); ++i) Rtvs[i].Attach(rtvs[i]);
        Dsv.Attach(dsv);
        Blend.Reset();
        context->OMGetBlendState(Blend.GetAddressOf(), Factor.data(), &Mask);
        Depth.Reset();
        context->OMGetDepthStencilState(Depth.GetAddressOf(), &StencilRef);
        Raster.Reset();
        context->RSGetState(Raster.GetAddressOf());
        ViewportCount = 4;
        context->RSGetViewports(&ViewportCount, Viewports.data());
        Vs.Reset();
        Ps.Reset();
        UINT classCount = 0;
        context->VSGetShader(Vs.GetAddressOf(), nullptr, &classCount);
        context->PSGetShader(Ps.GetAddressOf(), nullptr, &classCount);
        VsCb0.Reset();
        context->VSGetConstantBuffers(0, 1, VsCb0.ReleaseAndGetAddressOf());
        ID3D11ShaderResourceView* srvs[4] = {};
        context->VSGetShaderResources(0, 4, srvs);
        for (std::size_t i = 0; i < 4; ++i) VsSrvs[i].Attach(srvs[i]);
        Layout.Reset();
        context->IAGetInputLayout(Layout.GetAddressOf());
        context->IAGetPrimitiveTopology(&Topology);
        Vb0.Reset();
        context->IAGetVertexBuffers(0, 1, Vb0.ReleaseAndGetAddressOf(), &VbStride, &VbOffset);
    }

    bool Equals(const CallerStateSnapshot& b) const
    {
        for (std::size_t i = 0; i < Rtvs.size(); ++i) if (Rtvs[i].Get() != b.Rtvs[i].Get()) return false;
        if (Dsv.Get() != b.Dsv.Get() || Blend.Get() != b.Blend.Get() || Mask != b.Mask) return false;
        for (int i = 0; i < 4; ++i) if (Factor[i] != b.Factor[i]) return false;
        if (Depth.Get() != b.Depth.Get() || StencilRef != b.StencilRef || Raster.Get() != b.Raster.Get()) return false;
        if (ViewportCount != b.ViewportCount) return false;
        for (UINT i = 0; i < ViewportCount; ++i)
        {
            if (Viewports[i].TopLeftX != b.Viewports[i].TopLeftX
                || Viewports[i].TopLeftY != b.Viewports[i].TopLeftY
                || Viewports[i].Width != b.Viewports[i].Width
                || Viewports[i].Height != b.Viewports[i].Height
                || Viewports[i].MinDepth != b.Viewports[i].MinDepth
                || Viewports[i].MaxDepth != b.Viewports[i].MaxDepth)
            {
                return false;
            }
        }
        if (Vs.Get() != b.Vs.Get() || Ps.Get() != b.Ps.Get() || VsCb0.Get() != b.VsCb0.Get()) return false;
        for (std::size_t i = 0; i < VsSrvs.size(); ++i) if (VsSrvs[i].Get() != b.VsSrvs[i].Get()) return false;
        if (Topology != b.Topology || Layout.Get() != b.Layout.Get()) return false;
        if (Vb0.Get() != b.Vb0.Get() || VbStride != b.VbStride || VbOffset != b.VbOffset) return false;
        return true;
    }
};

bool ApplyCallerPoisonState(ID3D11Device* device, ID3D11DeviceContext* context)
{
    using Microsoft::WRL::ComPtr;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = 32;
    desc.Height = 32;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, tex.GetAddressOf())) || tex == nullptr)
    {
        return false;
    }
    ComPtr<ID3D11RenderTargetView> poisonRtv;
    if (FAILED(device->CreateRenderTargetView(tex.Get(), nullptr, poisonRtv.GetAddressOf())))
    {
        return false;
    }
    // Context bindings hold COM references for bound objects; distinct RTV and SRV resources avoid hazards.
    D3D11_TEXTURE2D_DESC srvTexDesc = desc;
    srvTexDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> srvTex;
    ComPtr<ID3D11ShaderResourceView> poisonSrv;
    if (FAILED(device->CreateTexture2D(&srvTexDesc, nullptr, srvTex.GetAddressOf()))
        || FAILED(device->CreateShaderResourceView(srvTex.Get(), nullptr, poisonSrv.GetAddressOf())))
    {
        return false;
    }

    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
    ComPtr<ID3D11BlendState> blendState;
    if (FAILED(device->CreateBlendState(&blendDesc, blendState.GetAddressOf()))) return false;

    D3D11_RASTERIZER_DESC rsDesc{};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_FRONT;
    rsDesc.DepthClipEnable = TRUE;
    ComPtr<ID3D11RasterizerState> rasterState;
    if (FAILED(device->CreateRasterizerState(&rsDesc, rasterState.GetAddressOf()))) return false;

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = 64;
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> cb;
    if (FAILED(device->CreateBuffer(&cbDesc, nullptr, cb.GetAddressOf()))) return false;

    ID3D11RenderTargetView* rawRtv = poisonRtv.Get();
    context->OMSetRenderTargets(1, &rawRtv, nullptr);
    const float factor[4] = {0.2F, 0.4F, 0.6F, 0.8F};
    context->OMSetBlendState(blendState.Get(), factor, 0x12345678U);
    const D3D11_VIEWPORT vp{11.5F, 13.25F, 317.0F, 151.0F, 0.3F, 0.9F};
    context->RSSetViewports(1, &vp);
    context->RSSetState(rasterState.Get());
    ID3D11Buffer* cbRaw = cb.Get();
    context->VSSetConstantBuffers(0, 1, &cbRaw);
    ID3D11ShaderResourceView* srvRaw = poisonSrv.Get();
    context->VSSetShaderResources(0, 1, &srvRaw);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    return true;
}

uint8_t LinearToSrgbByte(float x) noexcept
{
    if (!std::isfinite(x) || x <= 0.0F)
    {
        return 0U;
    }
    const double c = static_cast<double>(x > 1.0F ? 1.0F : x);
    const double s = (c <= 0.0031308) ? (12.92 * c) : (1.055 * std::pow(c, 1.0 / 2.4) - 0.055);
    const long rounded = std::lround(s * 255.0);
    if (rounded <= 0) return 0U;
    if (rounded >= 255) return 255U;
    return static_cast<uint8_t>(rounded);
}

void PutU16(std::uint8_t* dst, std::uint16_t value) noexcept
{
    dst[0] = static_cast<std::uint8_t>(value & 0xFFU);
    dst[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}

void PutU32(std::uint8_t* dst, std::uint32_t value) noexcept
{
    dst[0] = static_cast<std::uint8_t>(value & 0xFFU);
    dst[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
    dst[2] = static_cast<std::uint8_t>((value >> 16) & 0xFFU);
    dst[3] = static_cast<std::uint8_t>((value >> 24) & 0xFFU);
}

bool WriteTopDownBmp32(const std::filesystem::path& path, const std::vector<float>& rgba,
    std::uint32_t width, std::uint32_t height, std::string& errorMessage)
{
    std::error_code ec;
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty())
    {
        std::filesystem::create_directories(parent, ec);
        if (ec)
        {
            errorMessage = "failed to create output directory " + parent.string() + ": " + ec.message();
            return false;
        }
    }

    const std::uint32_t imageBytes = width * height * 4U;
    const std::uint32_t fileBytes = 54U + imageBytes;

    std::array<std::uint8_t, 54> header{};
    header[0] = static_cast<std::uint8_t>('B');
    header[1] = static_cast<std::uint8_t>('M');
    PutU32(header.data() + 2, fileBytes);
    PutU32(header.data() + 6, 0U);
    PutU32(header.data() + 10, 54U);
    PutU32(header.data() + 14, 40U);
    PutU32(header.data() + 18, width);
    PutU32(header.data() + 22, static_cast<std::uint32_t>(-static_cast<std::int32_t>(height)));
    PutU16(header.data() + 26, 1U);
    PutU16(header.data() + 28, 32U);
    PutU32(header.data() + 30, 0U);
    PutU32(header.data() + 34, imageBytes);

    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(imageBytes));
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * height; ++i)
    {
        const float r = rgba[i * 4];
        const float g = rgba[i * 4 + 1];
        const float b = rgba[i * 4 + 2];
        pixels[i * 4] = LinearToSrgbByte(b);
        pixels[i * 4 + 1] = LinearToSrgbByte(g);
        pixels[i * 4 + 2] = LinearToSrgbByte(r);
        pixels[i * 4 + 3] = 255U;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open())
    {
        errorMessage = "failed to open BMP output " + path.string();
        return false;
    }
    out.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
    out.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    out.flush();
    const bool writeOk = out.good();
    out.close();
    if (!writeOk)
    {
        std::filesystem::remove(path, ec);
        errorMessage = "failed writing BMP bytes to " + path.string();
        return false;
    }
    return true;
}
}

int main(int argc, char** argv)
{
    const std::string inputArg = (argc >= 2) ? argv[1] : "assets/catalogs/RealSky.bin";
    const std::string outputArg = (argc >= 3) ? argv[2] : "build/minimal-realsky.bmp";

    if (argc > 3 || inputArg.empty() || outputArg.empty())
    {
        return FailExit("Usage: TheStarsMinimalD3D11 [catalog.bin] [output.bmp]", 2);
    }

    const std::filesystem::path inputPath(inputArg);
    const std::filesystem::path outputPath(outputArg);
    if (inputPath.lexically_normal() == outputPath.lexically_normal())
    {
        return FailExit("Input catalog path and output BMP path must differ");
    }
    std::error_code eqEc;
    if (std::filesystem::exists(outputPath, eqEc)
        && std::filesystem::equivalent(inputPath, outputPath, eqEc) && !eqEc)
    {
        return FailExit("Output BMP path resolves to the input catalog file");
    }

    using Clock = std::chrono::steady_clock;
    auto msSince = [](const Clock::time_point& start, const Clock::time_point& end) -> double
    {
        return std::chrono::duration<double, std::milli>(end - start).count();
    };

    const CatalogFileLoader loader;
    const auto tLoadStart = Clock::now();
    auto loaded = loader.Load(inputPath);
    const auto tLoadEnd = Clock::now();
    if (!loaded.HasValue())
    {
        PrintResultError("Catalog repository Load(" + inputPath.string() + ")", loaded.Error());
        return 1;
    }
    const double loadMs = msSince(tLoadStart, tLoadEnd);

    const TheStars::Catalog& catalog = loaded.Value();
    const TheStars::CatalogMetadata& meta = catalog.Metadata();
    if (catalog.Size() == 0)
    {
        return FailExit("Loaded catalog is empty; expected non-empty sky");
    }
    std::size_t actualHeroFlags = 0;
    for (const TheStars::StarRecord& star : catalog.Stars())
    {
        if (star.IsHero()) ++actualHeroFlags;
    }
    if (actualHeroFlags != static_cast<std::size_t>(meta.HeroCount))
    {
        return FailExit("Metadata HeroCount does not match actual hero-flagged stars");
    }

    const auto expectedRule = FindExpectedRule(inputPath);
    if (expectedRule.has_value())
    {
        if (catalog.Size() != expectedRule->ExpectedStars
            || meta.HeroCount != expectedRule->ExpectedHeroes)
        {
            return FailExit("Known asset star/hero count mismatch for " + inputPath.filename().string());
        }
        if (meta.Origin != TheStars::CatalogOrigin::Hyg || meta.Origin == TheStars::CatalogOrigin::Procedural)
        {
            return FailExit("Expected non-procedural Hyg origin for real catalog " + inputPath.filename().string());
        }
        if (!meta.ReadOnly || !meta.HasCustomName)
        {
            return FailExit("Expected ReadOnly and HasCustomName metadata flags for real catalog");
        }
    }

    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    const char* driverName = "HARDWARE";
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels, 1, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf());
    if (FAILED(hr) || device == nullptr || context == nullptr)
    {
        device.Reset();
        context.Reset();
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, 1, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf());
        driverName = "WARP";
    }
    if (FAILED(hr) || device == nullptr || context == nullptr)
    {
        return FailExit("Failed to create D3D11 immediate device/context (hardware and WARP)");
    }

    D3D11_TEXTURE2D_DESC rtDesc{};
    rtDesc.Width = kRenderWidth;
    rtDesc.Height = kRenderHeight;
    rtDesc.MipLevels = 1;
    rtDesc.ArraySize = 1;
    rtDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    rtDesc.SampleDesc.Count = 1;
    rtDesc.Usage = D3D11_USAGE_DEFAULT;
    rtDesc.BindFlags = D3D11_BIND_RENDER_TARGET;

    ComPtr<ID3D11Texture2D> rtTexture;
    ComPtr<ID3D11RenderTargetView> rtRtv;
    ComPtr<ID3D11Texture2D> stagingTexture;
    if (FAILED(device->CreateTexture2D(&rtDesc, nullptr, rtTexture.GetAddressOf()))
        || FAILED(device->CreateRenderTargetView(rtTexture.Get(), nullptr, rtRtv.GetAddressOf())))
    {
        return FailExit("Failed to create caller render target texture/RTV");
    }
    D3D11_TEXTURE2D_DESC stagingDesc = rtDesc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&stagingDesc, nullptr, stagingTexture.GetAddressOf())))
    {
        return FailExit("Failed to create caller staging texture");
    }

    auto rendererResult = TheStars::D3D11Renderer::Create(device.Get(), context.Get());
    if (!rendererResult.HasValue())
    {
        PrintResultError("D3D11Renderer::Create", rendererResult.Error());
        return 1;
    }
    std::unique_ptr<TheStars::D3D11Renderer> renderer = std::move(rendererResult).Value();

    const auto tUploadStart = Clock::now();
    auto setResult = renderer->SetCatalog(catalog);
    const auto tUploadEnd = Clock::now();
    if (!setResult.HasValue())
    {
        PrintResultError("D3D11Renderer::SetCatalog", setResult.Error());
        return 1;
    }
    const double uploadMs = msSince(tUploadStart, tUploadEnd);

    auto resizeResult = renderer->ResizeTarget(kRenderWidth, kRenderHeight);
    if (!resizeResult.HasValue())
    {
        PrintResultError("D3D11Renderer::ResizeTarget", resizeResult.Error());
        return 1;
    }

    TheStars::RenderSettings settings{};
    settings.Exposure = 3.0F;
    settings.SizeMode = TheStars::StarSizeMode::Legacy;
    settings.LegacyPixelSigma = 1.0F;
    settings.AngularSigma = 1.0F;
    settings.Tonemapping = TheStars::ToneMapping::Off;
    settings.Output = TheStars::OutputTransform::Linear;
    settings.Bloom = TheStars::BloomMode::Classic;

    const TheStars::RenderTarget target{rtRtv.Get(), kRenderWidth, kRenderHeight};
    const float clearColor[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    context->ClearRenderTargetView(rtRtv.Get(), clearColor);

    if (!ApplyCallerPoisonState(device.Get(), context.Get()))
    {
        return FailExit("Failed to set caller poison state for restoration check");
    }
    CallerStateSnapshot stateBefore;
    stateBefore.Capture(context.Get());

    const auto tRenderStart = Clock::now();
    auto renderResult = renderer->Render(TheStars::Camera{}, settings, target);
    const auto tRenderEnd = Clock::now();
    if (!renderResult.HasValue())
    {
        PrintResultError("D3D11Renderer::Render", renderResult.Error());
        return 1;
    }

    context->CopyResource(stagingTexture.Get(), rtTexture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = context->Map(stagingTexture.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr) || mapped.pData == nullptr)
    {
        return FailExit("Failed to map staging texture for pixel readback");
    }
    std::vector<float> linearPixels(static_cast<std::size_t>(kRenderWidth) * kRenderHeight * 4);
    const std::size_t rowBytes = static_cast<std::size_t>(kRenderWidth) * 4 * sizeof(float);
    for (std::uint32_t y = 0; y < kRenderHeight; ++y)
    {
        const auto* src = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
        auto* dst = reinterpret_cast<std::uint8_t*>(linearPixels.data()) + y * rowBytes;
        std::memcpy(dst, src, rowBytes);
    }
    context->Unmap(stagingTexture.Get(), 0);
    const auto tReadbackEnd = Clock::now();

    CallerStateSnapshot stateAfter;
    stateAfter.Capture(context.Get());
    if (!stateBefore.Equals(stateAfter))
    {
        return FailExit("Caller D3D11 state was not restored unchanged after Render");
    }

    std::uint64_t nonBackgroundPixels = 0;
    for (std::size_t i = 0; i < linearPixels.size(); i += 4)
    {
        const double sum = static_cast<double>(linearPixels[i])
            + linearPixels[i + 1] + linearPixels[i + 2];
        if (sum > kNonBackgroundThreshold)
        {
            ++nonBackgroundPixels;
        }
    }

    const TheStars::RenderStatistics stats = renderer->GetStatistics();
    if (stats.CatalogStarCount != catalog.Size() || stats.CatalogStarCount == 0
        || stats.VisibleStarCount == 0 || stats.VisibleStarCount > catalog.Size()
        || nonBackgroundPixels == 0 || !stats.CountsValid || stats.FrameSequence != 1)
    {
        return FailExit("Render statistics or non-background pixel check failed");
    }
    if (stats.FrameTimeValid || stats.CpuGenerationTimeValid || stats.GpuTotalTimeValid || stats.HasGpuTimings())
    {
        return FailExit("Unexpected timing validity flag set in C21/C22 renderer");
    }

    std::string bmpError;
    if (!WriteTopDownBmp32(outputPath, linearPixels, kRenderWidth, kRenderHeight, bmpError))
    {
        return FailExit(bmpError);
    }

    const double renderSubmitMs = msSince(tRenderStart, tRenderEnd);
    const double renderAndReadbackMs = msSince(tRenderStart, tReadbackEnd);
    const std::uintmax_t bmpBytes = std::filesystem::file_size(outputPath);

    std::cout.setf(std::ios::fixed);
    std::cout.precision(3);
    std::cout << "RESULT input=" << inputPath.generic_string()
              << " output=" << outputPath.generic_string()
              << " driver=" << driverName
              << " width=" << kRenderWidth
              << " height=" << kRenderHeight
              << " stars=" << catalog.Size()
              << " heroes=" << meta.HeroCount
              << " origin=" << static_cast<std::uint32_t>(meta.Origin)
              << " catalogStars=" << stats.CatalogStarCount
              << " visibleStars=" << stats.VisibleStarCount
              << " nonBackgroundPixels=" << nonBackgroundPixels
              << " frameSequence=" << stats.FrameSequence
              << " countsValid=" << (stats.CountsValid ? 1 : 0)
              << " stateRestored=1"
              << " loadMs=" << loadMs
              << " uploadMs=" << uploadMs
              << " renderSubmitMs=" << renderSubmitMs
              << " renderAndReadbackMs=" << renderAndReadbackMs
              << " bmpBytes=" << bmpBytes
              << '\n';

    std::cout << "Data licenses: RealSky HYG CC BY-SA 4.0; expanded HYG v42 + Tycho-2 catalogs include Tycho-2 CC BY-NC 3.0 IGO (NonCommercial) - see DATA_LICENSE.txt and assets/data/hyg_v42_tycho2_NOTICE.txt.\n";
    if (expectedRule.has_value() && inputPath.filename().string() != "RealSky.bin")
    {
        std::cout << "Expanded catalog license: HYG CC BY-SA 4.0 + Tycho-2 CC BY-NC 3.0 IGO (NonCommercial restriction applies).\n";
    }
    return 0;
}
