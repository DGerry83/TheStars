#include "benchmark_capture.h"

#include "TheStars/Core/Error.h"
#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderTarget.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <system_error>
#include <thread>

namespace
{
using Microsoft::WRL::ComPtr;

std::string EscapeJson(std::string_view s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s)
    {
        if (c == '"' || c == '\\')
        {
            out.push_back('\\');
            out.push_back(c);
        }
        else if (static_cast<unsigned char>(c) < 0x20)
        {
            out += "\\u00";
            const char hex[] = "0123456789abcdef";
            out.push_back(hex[(static_cast<unsigned char>(c) >> 4) & 0xF]);
            out.push_back(hex[static_cast<unsigned char>(c) & 0xF]);
        }
        else
        {
            out.push_back(c);
        }
    }
    return out;
}

TheStars::Error MakeCaptureError(const std::string& msg, const char* field, HRESULT hr = S_OK)
{
    TheStars::Error e(TheStars::ErrorCode::RenderInitializationFailed, msg);
    e.Field = field;
    if (FAILED(hr))
    {
        e.PlatformCode = static_cast<std::int64_t>(hr);
    }
    return e;
}
} // namespace

namespace TheStars
{
Result<None> CaptureBenchmarkPixels(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    D3D11Renderer* renderer,
    const IFileSystem& fileSystem,
    const std::filesystem::path& captureDir,
    bool overwrite,
    double maxEventWaitMs,
    const std::vector<BenchmarkScenario>& scenarios)
{
    if (device == nullptr || context == nullptr || renderer == nullptr || scenarios.empty())
    {
        return Result<None>::Failure(MakeCaptureError("Benchmark pixel capture received null context or empty scenarios", "capture"));
    }

    const std::filesystem::path indexPath = captureDir / "capture_index.json";
    const auto indexExists = fileSystem.Exists(indexPath);
    if (indexExists.HasError())
    {
        return Result<None>::Failure(indexExists.Error());
    }
    if (!overwrite && indexExists.Value())
    {
        Error e(ErrorCode::FileWriteFailed, "Capture output file already exists (pass --overwrite to replace): " + indexPath.string());
        e.Field = "captureDir";
        return Result<None>::Failure(e);
    }
    for (const BenchmarkScenario& s : scenarios)
    {
        const std::filesystem::path rawPath = captureDir / (s.Id + ".rgba");
        const auto exists = fileSystem.Exists(rawPath);
        if (exists.HasError())
        {
            return Result<None>::Failure(exists.Error());
        }
        if (!overwrite && exists.Value())
        {
            Error e(ErrorCode::FileWriteFailed, "Capture output file already exists (pass --overwrite to replace): " + rawPath.string());
            e.Field = "captureDir";
            return Result<None>::Failure(e);
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(captureDir, ec);
    if (ec)
    {
        return Result<None>::Failure(MakeCaptureError("Failed to create capture directory: " + captureDir.string(), "captureDir"));
    }

    ComPtr<ID3D11Query> eventQuery;
    D3D11_QUERY_DESC qdesc{};
    qdesc.Query = D3D11_QUERY_EVENT;
    const HRESULT hrQuery = device->CreateQuery(&qdesc, eventQuery.GetAddressOf());
    if (FAILED(hrQuery) || eventQuery == nullptr)
    {
        return Result<None>::Failure(MakeCaptureError("Failed to create capture event query", "captureEventQuery", hrQuery));
    }

    auto waitEvent = [&](double maxWait) -> Result<None>
    {
        const auto start = std::chrono::steady_clock::now();
        while (true)
        {
            const HRESULT hr = context->GetData(eventQuery.Get(), nullptr, 0, static_cast<UINT>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
            if (hr == S_OK)
            {
                return Result<None>::Success();
            }
            if (hr != S_FALSE)
            {
                return Result<None>::Failure(MakeCaptureError("Capture event query GetData failed", "captureEventQuery", hr));
            }
            const double elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            if (elapsed >= maxWait)
            {
                return Result<None>::Failure(MakeCaptureError("Benchmark capture event synchronization timeout", "captureSync"));
            }
            std::this_thread::yield();
        }
    };

    ComPtr<ID3D11Texture2D> targetTexture;
    ComPtr<ID3D11RenderTargetView> targetRtv;
    ComPtr<ID3D11Texture2D> stagingTexture;
    std::uint32_t curW = 0;
    std::uint32_t curH = 0;
    const Catalog* lastCatalog = nullptr;
    constexpr std::uint32_t kCaptureSettleFrames = 4;
    const float black[4] = {0.0F, 0.0F, 0.0F, 1.0F};
    std::vector<std::uint8_t> rgba;

    std::string indexJson = "{\"schemaVersion\":1,\"format\":\"RGBA8_UNORM\",\"origin\":\"top-left\",\"rowOrder\":\"row-major RGBA tightly packed\",\"scenarios\":[";

    for (std::size_t i = 0; i < scenarios.size(); ++i)
    {
        const BenchmarkScenario& s = scenarios[i];
        if (targetRtv == nullptr || curW != s.Width || curH != s.Height)
        {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = s.Width;
            desc.Height = s.Height;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;

            ComPtr<ID3D11Texture2D> newTex;
            ComPtr<ID3D11RenderTargetView> newRtv;
            HRESULT hr = device->CreateTexture2D(&desc, nullptr, newTex.GetAddressOf());
            if (FAILED(hr) || newTex == nullptr)
            {
                return Result<None>::Failure(MakeCaptureError("Failed to create capture target texture", "captureTarget", hr));
            }
            hr = device->CreateRenderTargetView(newTex.Get(), nullptr, newRtv.GetAddressOf());
            if (FAILED(hr) || newRtv == nullptr)
            {
                return Result<None>::Failure(MakeCaptureError("Failed to create capture target RTV", "captureTarget", hr));
            }

            D3D11_TEXTURE2D_DESC sdesc = desc;
            sdesc.Usage = D3D11_USAGE_STAGING;
            sdesc.BindFlags = 0;
            sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> newStaging;
            hr = device->CreateTexture2D(&sdesc, nullptr, newStaging.GetAddressOf());
            if (FAILED(hr) || newStaging == nullptr)
            {
                return Result<None>::Failure(MakeCaptureError("Failed to create capture staging texture", "captureStaging", hr));
            }

            const auto resize = renderer->ResizeTarget(s.Width, s.Height);
            if (resize.HasError())
            {
                return Result<None>::Failure(resize.Error());
            }
            targetTexture = std::move(newTex);
            targetRtv = std::move(newRtv);
            stagingTexture = std::move(newStaging);
            curW = s.Width;
            curH = s.Height;
        }

        if (s.CatalogSnapshot.get() != lastCatalog)
        {
            const auto setCat = renderer->SetCatalog(*s.CatalogSnapshot);
            if (setCat.HasError())
            {
                return Result<None>::Failure(setCat.Error());
            }
            lastCatalog = s.CatalogSnapshot.get();
        }

        const RenderTarget rt{targetRtv.Get(), s.Width, s.Height};
        for (std::uint32_t frame = 0; frame < kCaptureSettleFrames + 1u; ++frame)
        {
            context->ClearRenderTargetView(targetRtv.Get(), black);
            const auto renderRes = renderer->Render(s.Camera, s.Settings, rt);
            if (renderRes.HasError())
            {
                return Result<None>::Failure(renderRes.Error());
            }
            context->End(eventQuery.Get());
            context->Flush();
            const auto waited = waitEvent(maxEventWaitMs);
            if (waited.HasError())
            {
                return Result<None>::Failure(waited.Error());
            }
        }

        context->CopyResource(stagingTexture.Get(), targetTexture.Get());
        context->Flush();

        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT hrMap = context->Map(stagingTexture.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(hrMap))
        {
            return Result<None>::Failure(MakeCaptureError("Capture staging texture Map failed", "captureMap", hrMap));
        }
        const std::size_t rowBytes = static_cast<std::size_t>(s.Width) * 4u;
        rgba.resize(rowBytes * s.Height);
        const auto* src = static_cast<const std::uint8_t*>(mapped.pData);
        for (std::uint32_t y = 0; y < s.Height; ++y)
        {
            std::memcpy(rgba.data() + static_cast<std::size_t>(y) * rowBytes,
                        src + static_cast<std::size_t>(y) * mapped.RowPitch,
                        rowBytes);
        }
        context->Unmap(stagingTexture.Get(), 0);

        const std::filesystem::path rawPath = captureDir / (s.Id + ".rgba");
        const auto* bytes = reinterpret_cast<const std::byte*>(rgba.data());
        const auto writeRes = fileSystem.WriteAtomic(rawPath, std::span<const std::byte>(bytes, rgba.size()), true);
        if (writeRes.HasError())
        {
            return Result<None>::Failure(writeRes.Error());
        }

        if (i != 0)
        {
            indexJson.push_back(',');
        }
        indexJson += "{\"id\":\"" + EscapeJson(s.Id) + "\",\"width\":" + std::to_string(s.Width)
            + ",\"height\":" + std::to_string(s.Height) + ",\"rawBytes\":" + std::to_string(rgba.size())
            + ",\"fileName\":\"" + EscapeJson(rawPath.filename().string()) + "\"}";
    }

    indexJson += "]}";
    const auto writeIndex = fileSystem.WriteAtomic(indexPath, std::span<const std::byte>(reinterpret_cast<const std::byte*>(indexJson.data()), indexJson.size()), true);
    if (writeIndex.HasError())
    {
        return Result<None>::Failure(writeIndex.Error());
    }
    return Result<None>::Success();
}
}
