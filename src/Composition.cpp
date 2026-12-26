#include "Composition.h"
#include "Infrastructure/Generator/Win32Window.h"
#include "Infrastructure/Generator/Win32InputRouter.h"
#include "Infrastructure/Generator/ImGuiStyle.h"
#include "Infrastructure/Generator/ImGuiGeneratorView.h"
#include "Infrastructure/Generator/UiStrings.h"
#include "Infrastructure/Generator/Win32FileDialog.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/JsonSessionRepository.h"
#include "Infrastructure/Generation/StandardGenerationExecutor.h"
#include "Infrastructure/Export/WicImageEncoder.h"
#include "Infrastructure/Export/D3D11CubemapRenderer.h"
#include "Infrastructure/Rendering/RendererStatisticsSource.h"
#include "Core/Rendering/CoordinateTransform.h"

#include "Application/Catalog/CatalogPublisher.h"
#include "Application/Export/ExportCoordinator.h"
#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generator/GeneratorPresenter.h"
#include "Application/Generator/GeneratorStateView.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <wincodec.h>

#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/Result.h"
#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderStatistics.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using namespace TheStars;

namespace
{
constexpr int kSmokeFrameCount = 5;
constexpr char kSmokeSuccessLine[] =
    "smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1";
const ViewportCameraState kSmokeSessionCamera{23.5F, -7.5F, 52.0F};

class ScopedComMta final
{
public:
    ScopedComMta() noexcept
    {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr))
        {
            Initialized_ = true;
            ResultHr_ = hr;
        }
        else
        {
            Initialized_ = false;
            ResultHr_ = hr;
        }
    }

    ~ScopedComMta() noexcept
    {
        if (Initialized_)
        {
            CoUninitialize();
        }
    }

    ScopedComMta(const ScopedComMta&) = delete;
    ScopedComMta& operator=(const ScopedComMta&) = delete;

    bool Succeeded() const noexcept { return Initialized_; }
    HRESULT Result() const noexcept { return ResultHr_; }

private:
    bool Initialized_ = false;
    HRESULT ResultHr_ = E_FAIL;
};

class ScopedTempDirCleanup final
{
public:
    void Assign(std::filesystem::path path)
    {
        Path_ = std::move(path);
    }

    ~ScopedTempDirCleanup() noexcept
    {
        if (!Path_.empty())
        {
            std::error_code ec;
            std::filesystem::remove_all(Path_, ec);
        }
    }

private:
    std::filesystem::path Path_;
};

std::wstring ReadEnvWide(const wchar_t* name) noexcept
{
    wchar_t buffer[32768]{};
    const DWORD length = GetEnvironmentVariableW(name, buffer, 32768U);
    if (length == 0U || length >= 32768U)
    {
        return std::wstring{};
    }
    return std::wstring(buffer, static_cast<std::size_t>(length));
}

std::filesystem::path Utf8ToPath(std::string_view utf8)
{
    if (utf8.empty())
    {
        return std::filesystem::path{};
    }
    const int wideLength = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (wideLength <= 0)
    {
        return std::filesystem::path(std::string(utf8));
    }
    std::wstring wide(static_cast<std::size_t>(wideLength), L'\0');
    MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), wideLength);
    return std::filesystem::path(std::move(wide));
}

std::string PathToUtf8String(const std::filesystem::path& path)
{
    const std::wstring wide = path.native();
    if (wide.empty())
    {
        return {};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
    {
        return {};
    }
    std::string utf8(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr);
    return utf8;
}

std::filesystem::path GetExecutableDir()
{
    wchar_t exePath[4096]{};
    const DWORD length = GetModuleFileNameW(nullptr, exePath, 4096U);
    if (length == 0U || length >= 4096U)
    {
        return std::filesystem::current_path();
    }
    return std::filesystem::path(std::wstring(exePath, length)).parent_path();
}

void PrintError(const char* context, const Error& error)
{
    std::cerr << "TheStars Generator error (" << context << "): " << error.Message
              << " [code=" << static_cast<std::uint32_t>(error.Code) << ']';
    if (error.Field.has_value())
    {
        std::cerr << " [field=" << *error.Field << ']';
    }
    if (error.Path.has_value())
    {
        std::cerr << " [path=" << PathToUtf8String(*error.Path) << ']';
    }
    if (error.PlatformCode.has_value())
    {
        std::cerr << " [platformCode=" << *error.PlatformCode << ']';
    }
    std::cerr << '\n';
}

std::filesystem::path FindBundledRealSkyPath(WindowsFileSystem& fileSystem)
{
    const std::filesystem::path exeDir = GetExecutableDir();
    const std::filesystem::path sourceRoot = Utf8ToPath(THESTARS_SOURCE_DIR);
    const std::array<std::filesystem::path, 3> candidates{
        (exeDir.parent_path() / L"assets" / L"catalogs" / L"RealSky.bin"),
        (exeDir / L"assets" / L"catalogs" / L"RealSky.bin"),
        (sourceRoot / L"assets" / L"catalogs" / L"RealSky.bin")};
    for (const auto& candidate : candidates)
    {
        const auto exists = fileSystem.Exists(candidate);
        if (exists.HasValue() && exists.Value())
        {
            std::error_code ec;
            const auto absolutePath = std::filesystem::absolute(candidate, ec);
            return ec ? candidate : absolutePath.lexically_normal();
        }
    }
    return candidates[2];
}

std::filesystem::path ResolveDefaultExportFolder()
{
    PWSTR docsWide = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &docsWide);
    std::filesystem::path result;
    if (SUCCEEDED(hr) && docsWide != nullptr)
    {
        result = std::filesystem::path(std::wstring(docsWide));
        CoTaskMemFree(docsWide);
    }
    else
    {
        result = std::filesystem::path(ReadEnvWide(L"USERPROFILE")) / L"Documents";
    }
    return result / L"TheStars" / L"Exports";
}

std::filesystem::path ResolveAppDataBase()
{
    const std::wstring appData = ReadEnvWide(L"APPDATA");
    if (!appData.empty())
    {
        return std::filesystem::path(appData);
    }
    PWSTR knownWide = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_DEFAULT, nullptr, &knownWide);
    std::filesystem::path fallback;
    if (SUCCEEDED(hr) && knownWide != nullptr)
    {
        fallback = std::filesystem::path(std::wstring(knownWide));
        CoTaskMemFree(knownWide);
        return fallback;
    }
    return std::filesystem::temp_directory_path();
}

bool SetClientSizePixels(HWND hwnd, std::uint32_t width, std::uint32_t height) noexcept
{
    RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_EXSTYLE));
    const UINT dpi = GetDpiForWindow(hwnd);
    if (!AdjustWindowRectExForDpi(&rect, style, FALSE, exStyle, dpi != 0U ? dpi : 96U))
    {
        return false;
    }
    return SetWindowPos(
               hwnd,
               nullptr,
               0,
               0,
               rect.right - rect.left,
               rect.bottom - rect.top,
               SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
}

std::uint32_t QueryComRefCount(IUnknown* object) noexcept
{
    const ULONG afterAdd = object->AddRef();
    object->Release();
    return static_cast<std::uint32_t>(afterAdd);
}

struct Matrix3Columns
{
    Vector3 Columns[3]{};
};

Matrix3Columns EulerToMatrix(const EulerDegrees& euler)
{
    Matrix3Columns m{};
    m.Columns[0] = RotateDirection(Vector3{1.0F, 0.0F, 0.0F}, euler);
    m.Columns[1] = RotateDirection(Vector3{0.0F, 1.0F, 0.0F}, euler);
    m.Columns[2] = RotateDirection(Vector3{0.0F, 0.0F, 1.0F}, euler);
    return m;
}

Vector3 MulMatrixVec(const Matrix3Columns& m, const Vector3& v) noexcept
{
    return Vector3{
        m.Columns[0].X * v.X + m.Columns[1].X * v.Y + m.Columns[2].X * v.Z,
        m.Columns[0].Y * v.X + m.Columns[1].Y * v.Y + m.Columns[2].Y * v.Z,
        m.Columns[0].Z * v.X + m.Columns[1].Z * v.Y + m.Columns[2].Z * v.Z};
}

Matrix3Columns MulMatrix(const Matrix3Columns& a, const Matrix3Columns& b) noexcept
{
    Matrix3Columns out{};
    out.Columns[0] = MulMatrixVec(a, b.Columns[0]);
    out.Columns[1] = MulMatrixVec(a, b.Columns[1]);
    out.Columns[2] = MulMatrixVec(a, b.Columns[2]);
    return out;
}

Matrix3Columns TransposeMatrix(const Matrix3Columns& m) noexcept
{
    Matrix3Columns t{};
    t.Columns[0] = Vector3{m.Columns[0].X, m.Columns[1].X, m.Columns[2].X};
    t.Columns[1] = Vector3{m.Columns[0].Y, m.Columns[1].Y, m.Columns[2].Y};
    t.Columns[2] = Vector3{m.Columns[0].Z, m.Columns[1].Z, m.Columns[2].Z};
    return t;
}

Camera BuildCompensatedCamera(
    const Camera& baseCamera,
    const EulerDegrees& uploadedRotation,
    const EulerDegrees& viewRotation) noexcept
{
    if (uploadedRotation == viewRotation)
    {
        return baseCamera;
    }
    const Matrix3Columns m = MulMatrix(
        EulerToMatrix(uploadedRotation),
        TransposeMatrix(EulerToMatrix(viewRotation)));
    Camera compensated = baseCamera;
    compensated.Right = MulMatrixVec(m, baseCamera.Right);
    compensated.Up = MulMatrixVec(m, baseCamera.Up);
    compensated.Forward = MulMatrixVec(m, baseCamera.Forward);
    return compensated;
}

struct BackbufferReadStats
{
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
    std::uint64_t NonBlackPixels = 0;
    std::uint64_t ViewportNonBlackPixels = 0;
    std::uint64_t PanelNonBlackPixels = 0;
};

Result<BackbufferReadStats> ReadBackBackbuffer(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    IDXGISwapChain* swapChain,
    const GeneratorLayout& layout,
    std::vector<std::uint8_t>* outRgbaBytes)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> backBuffer;
    const HRESULT getBufferHr = swapChain->GetBuffer(
        0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(backBuffer.GetAddressOf()));
    if (FAILED(getBufferHr))
    {
        return Result<BackbufferReadStats>::Failure(Error{
            ErrorCode::ReadbackFailed, "Backbuffer GetBuffer failed", std::nullopt,
            std::string("backbuffer"), std::nullopt, static_cast<std::int64_t>(getBufferHr)});
    }

    D3D11_TEXTURE2D_DESC desc{};
    backBuffer->GetDesc(&desc);

    D3D11_TEXTURE2D_DESC stagingDesc = desc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    stagingDesc.MiscFlags = 0;
    stagingDesc.MipLevels = 1;
    stagingDesc.ArraySize = 1;

    ComPtr<ID3D11Texture2D> staging;
    const HRESULT createHr = device->CreateTexture2D(&stagingDesc, nullptr, &staging);
    if (FAILED(createHr))
    {
        return Result<BackbufferReadStats>::Failure(Error{
            ErrorCode::ReadbackFailed, "Backbuffer staging texture creation failed", std::nullopt,
            std::string("staging"), std::nullopt, static_cast<std::int64_t>(createHr)});
    }

    context->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, backBuffer.Get(), 0, nullptr);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT mapHr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(mapHr))
    {
        return Result<BackbufferReadStats>::Failure(Error{
            ErrorCode::ReadbackFailed, "Backbuffer staging Map failed", std::nullopt,
            std::string("map"), std::nullopt, static_cast<std::int64_t>(mapHr)});
    }

    BackbufferReadStats stats{};
    stats.Width = desc.Width;
    stats.Height = desc.Height;
    if (outRgbaBytes != nullptr)
    {
        outRgbaBytes->resize(static_cast<std::size_t>(desc.Width) * desc.Height * 4U);
    }

    const int vx0 = std::clamp(static_cast<int>(std::lround(layout.Viewport.Left)), 0, static_cast<int>(desc.Width));
    const int vx1 = std::clamp(static_cast<int>(std::lround(layout.Viewport.Right)), vx0, static_cast<int>(desc.Width));
    const int vy0 = std::clamp(static_cast<int>(std::lround(layout.Viewport.Top)), 0, static_cast<int>(desc.Height));
    const int vy1 = std::clamp(static_cast<int>(std::lround(layout.Viewport.Bottom)), vy0, static_cast<int>(desc.Height));
    const int px0 = std::clamp(static_cast<int>(std::lround(layout.Panel.Left)), 0, static_cast<int>(desc.Width));
    const int px1 = std::clamp(static_cast<int>(std::lround(layout.Panel.Right)), px0, static_cast<int>(desc.Width));
    const int py0 = std::clamp(static_cast<int>(std::lround(layout.Panel.Top)), 0, static_cast<int>(desc.Height));
    const int py1 = std::clamp(static_cast<int>(std::lround(layout.Panel.Bottom)), py0, static_cast<int>(desc.Height));

    for (std::uint32_t y = 0; y < desc.Height; ++y)
    {
        const auto* src = static_cast<const std::uint8_t*>(mapped.pData) +
                          static_cast<std::size_t>(y) * mapped.RowPitch;
        std::uint8_t* dst = outRgbaBytes != nullptr
            ? outRgbaBytes->data() + static_cast<std::size_t>(y) * desc.Width * 4U
            : nullptr;
        for (std::uint32_t x = 0; x < desc.Width; ++x)
        {
            const std::uint8_t r = src[x * 4U + 0U];
            const std::uint8_t g = src[x * 4U + 1U];
            const std::uint8_t b = src[x * 4U + 2U];
            const bool lit = (r != 0U || g != 0U || b != 0U);
            if (lit)
            {
                ++stats.NonBlackPixels;
            }
            if (lit && static_cast<int>(x) >= vx0 && static_cast<int>(x) < vx1 &&
                static_cast<int>(y) >= vy0 && static_cast<int>(y) < vy1)
            {
                ++stats.ViewportNonBlackPixels;
            }
            if (lit && layout.Panel.Right > layout.Panel.Left &&
                static_cast<int>(x) >= px0 && static_cast<int>(x) < px1 &&
                static_cast<int>(y) >= py0 && static_cast<int>(y) < py1)
            {
                ++stats.PanelNonBlackPixels;
            }
            if (dst != nullptr)
            {
                dst[x * 4U + 0U] = r;
                dst[x * 4U + 1U] = g;
                dst[x * 4U + 2U] = b;
                dst[x * 4U + 3U] = src[x * 4U + 3U];
            }
        }
    }
    context->Unmap(staging.Get(), 0);
    return Result<BackbufferReadStats>::Success(stats);
}

void StoreLe32(std::uint8_t* dst, std::uint32_t value) noexcept
{
    dst[0] = static_cast<std::uint8_t>(value & 0xFFU);
    dst[1] = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
    dst[2] = static_cast<std::uint8_t>((value >> 16U) & 0xFFU);
    dst[3] = static_cast<std::uint8_t>((value >> 24U) & 0xFFU);
}

Result<None> WriteTopDown32Bmp(
    const std::filesystem::path& path,
    const std::vector<std::uint8_t>& rgba,
    std::uint32_t width,
    std::uint32_t height)
{
    if (width == 0U || height == 0U || rgba.size() != static_cast<std::size_t>(width) * height * 4U)
    {
        return Result<None>::Failure(Error{ErrorCode::InvalidInput, "Invalid BMP pixel buffer size"});
    }

    std::vector<std::uint8_t> bgra(rgba.size());
    for (std::size_t i = 0; i < rgba.size(); i += 4U)
    {
        bgra[i + 0U] = rgba[i + 2U];
        bgra[i + 1U] = rgba[i + 1U];
        bgra[i + 2U] = rgba[i + 0U];
        bgra[i + 3U] = rgba[i + 3U];
    }

    const std::uint32_t imageBytes = width * height * 4U;
    std::array<std::uint8_t, 54> header{};
    header[0] = 'B';
    header[1] = 'M';
    StoreLe32(header.data() + 2, 54U + imageBytes);
    StoreLe32(header.data() + 10, 54U);
    StoreLe32(header.data() + 14, 40U);
    StoreLe32(header.data() + 18, width);
    StoreLe32(header.data() + 22, static_cast<std::uint32_t>(-static_cast<std::int32_t>(height)));
    header[26] = 1U;
    header[28] = 32U;
    StoreLe32(header.data() + 34, imageBytes);
    StoreLe32(header.data() + 38, 2835U);
    StoreLe32(header.data() + 42, 2835U);

    std::error_code ec;
    if (path.has_parent_path())
    {
        std::filesystem::create_directories(path.parent_path(), ec);
    }

    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open())
    {
        return Result<None>::Failure(Error{ErrorCode::FileWriteFailed, "Could not open preview BMP for writing", path});
    }
    stream.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
    stream.write(
        reinterpret_cast<const char*>(bgra.data()),
        static_cast<std::streamsize>(bgra.size()));
    stream.flush();
    const bool good = stream.good();
    stream.close();
    if (!good)
    {
        return Result<None>::Failure(Error{ErrorCode::FileWriteFailed, "Failed writing preview BMP bytes", path});
    }
    return Result<None>::Success();
}

Catalog BuildCatalogWithRotation(const Catalog& active, const EulerDegrees& rotation)
{
    CatalogMetadata metadata = active.Metadata();
    metadata.Rotation = rotation;
    return Catalog(active.Id(), std::move(metadata), active.Stars(), active.RecipeVersion());
}

class ScopedRendererCatalogRestore final
{
public:
    ScopedRendererCatalogRestore(
        D3D11Renderer& renderer,
        const std::shared_ptr<const Catalog>& priorCatalog,
        bool priorWasEmpty)
        : Renderer_(&renderer),
          PriorCatalog_(priorCatalog),
          PriorWasEmpty_(priorWasEmpty)
    {
    }

    ~ScopedRendererCatalogRestore() noexcept
    {
        RestoreNow();
    }

    ScopedRendererCatalogRestore(const ScopedRendererCatalogRestore&) = delete;
    ScopedRendererCatalogRestore& operator=(const ScopedRendererCatalogRestore&) = delete;

    void RestoreNow() noexcept
    {
        if (Restored_)
        {
            return;
        }
        Restored_ = true;
        if (Renderer_ == nullptr)
        {
            RestoreFailed_ = true;
            return;
        }
        try
        {
            Result<None> result = Result<None>::Success();
            if (PriorCatalog_ != nullptr && !PriorWasEmpty_)
            {
                result = Renderer_->SetCatalog(*PriorCatalog_);
            }
            else
            {
                const Catalog emptyCatalog;
                result = Renderer_->SetCatalog(emptyCatalog);
            }
            if (result.HasError())
            {
                RestoreFailed_ = true;
                RestoreError_ = result.Error();
            }
        }
        catch (...)
        {
            RestoreFailed_ = true;
            RestoreError_.reset();
        }
    }

    bool RestoreFailed() const noexcept { return RestoreFailed_; }
    const std::optional<Error>& RestoreError() const noexcept { return RestoreError_; }

private:
    D3D11Renderer* Renderer_ = nullptr;
    std::shared_ptr<const Catalog> PriorCatalog_;
    bool PriorWasEmpty_ = false;
    bool Restored_ = false;
    bool RestoreFailed_ = false;
    std::optional<Error> RestoreError_;
};

Result<std::vector<std::uint8_t>> DecodePngRgba8Bytes(
    const std::filesystem::path& path,
    std::uint32_t& width,
    std::uint32_t& height)
{
    using Microsoft::WRL::ComPtr;
    const auto failWic = [&path](HRESULT hr, const char* stage) -> Result<std::vector<std::uint8_t>>
    {
        return Result<std::vector<std::uint8_t>>::Failure(Error{
            ErrorCode::ReadbackFailed,
            std::string("WIC PNG decode failed at stage: ") + stage,
            path,
            std::string("pngDecode"),
            std::nullopt,
            static_cast<std::int64_t>(hr)});
    };

    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        __uuidof(IWICImagingFactory), reinterpret_cast<void**>(factory.GetAddressOf()));
    if (FAILED(hr)) return failWic(hr, "CoCreateInstance");

    ComPtr<IWICBitmapDecoder> decoder;
    hr = factory->CreateDecoderFromFilename(
        path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
        decoder.GetAddressOf());
    if (FAILED(hr)) return failWic(hr, "CreateDecoderFromFilename");

    ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, frame.GetAddressOf());
    if (FAILED(hr)) return failWic(hr, "GetFrame");

    UINT w = 0;
    UINT h = 0;
    hr = frame->GetSize(&w, &h);
    if (FAILED(hr) || w == 0U || h == 0U) return failWic(FAILED(hr) ? hr : E_FAIL, "GetSize");

    const std::uint64_t byteCount64 = static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) * 4ULL;
    if (byteCount64 > static_cast<std::uint64_t>(0xFFFFFFFFU)) return failWic(E_FAIL, "SizeOverflow");

    ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(converter.GetAddressOf());
    if (FAILED(hr)) return failWic(hr, "CreateFormatConverter");

    hr = converter->Initialize(
        frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0F, WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) return failWic(hr, "ConverterInitialize");

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(byteCount64));
    const UINT stride = w * 4U;
    hr = converter->CopyPixels(nullptr, stride, static_cast<UINT>(bytes.size()), bytes.data());
    if (FAILED(hr)) return failWic(hr, "CopyPixels");

    width = w;
    height = h;
    return Result<std::vector<std::uint8_t>>::Success(std::move(bytes));
}

std::vector<std::uint8_t> FloatsToRgba8(const std::vector<float>& floats)
{
    std::vector<std::uint8_t> bytes(floats.size());
    for (std::size_t i = 0; i < floats.size(); ++i)
    {
        const double clamped = std::clamp(static_cast<double>(floats[i]), 0.0, 1.0);
        bytes[i] = static_cast<std::uint8_t>(std::lround(clamped * 255.0));
    }
    return bytes;
}

std::size_t CountByteMismatches(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b)
{
    if (a.size() != b.size())
    {
        return a.size() + b.size() + 1U;
    }
    std::size_t mismatches = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (a[i] != b[i])
        {
            ++mismatches;
        }
    }
    return mismatches;
}

bool VerifyInitialWindowProperties(const Win32Window& window, std::string& failureReason)
{
    HWND hwnd = window.Hwnd();
    RECT rect{};
    if (GetClientRect(hwnd, &rect) == FALSE)
    {
        failureReason = "GetClientRect failed";
        return false;
    }
    if (rect.right - rect.left != static_cast<LONG>(Win32Window::DefaultClientWidth) ||
        rect.bottom - rect.top != static_cast<LONG>(Win32Window::DefaultClientHeight))
    {
        failureReason = "initial client size mismatch";
        return false;
    }

    wchar_t title[64]{};
    const int titleLength = GetWindowTextW(hwnd, title, 64);
    if (titleLength <= 0 || std::wstring_view(title, static_cast<std::size_t>(titleLength)) != L"TheStars Generator")
    {
        failureReason = "window title mismatch";
        return false;
    }

    const DPI_AWARENESS_CONTEXT dpiContext = GetWindowDpiAwarenessContext(hwnd);
    if (GetAwarenessFromDpiAwarenessContext(dpiContext) != DPI_AWARENESS_PER_MONITOR_AWARE ||
        AreDpiAwarenessContextsEqual(dpiContext, DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) == FALSE)
    {
        failureReason = "window DPI awareness context is not per-monitor V2";
        return false;
    }
    return true;
}

std::intptr_t ClientMessageLParam(std::int32_t x, std::int32_t y) noexcept
{
    const auto low = static_cast<std::uint32_t>(static_cast<std::uint16_t>(x));
    const auto high = static_cast<std::uint32_t>(static_cast<std::uint16_t>(y));
    return static_cast<std::intptr_t>(low | (high << 16U));
}

bool VerifySmokeInputRouting(Win32Window& window, Win32InputRouter& router, std::string& failureReason)
{
    HWND hwnd = window.Hwnd();
    if (window.Context() != nullptr)
    {
        ImGuiContext* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(window.Context());
        ImGuiIO& io = ImGui::GetIO();
        io.WantCaptureMouse = false;
        io.WantCaptureKeyboard = false;
        io.WantTextInput = false;
        ImGui::SetCurrentContext(previous);
    }
    router.SetCameraState(ViewportCameraState{});
    router.SetUiVisible(true);
    if (router.Hwnd() != hwnd || router.IsMouseCaptured() || !router.UiVisible() ||
        !(router.CameraState() == ViewportCameraState{}))
    {
        failureReason = "input router initial state mismatch";
        return false;
    }

    SendMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, ClientMessageLParam(400, 300));
    if (!router.IsMouseCaptured() || GetCapture() != hwnd)
    {
        failureReason = "RMB press did not acquire owned Win32 capture";
        return false;
    }

    SendMessageW(hwnd, WM_MOUSEMOVE, MK_RBUTTON, ClientMessageLParam(408, 296));
    if (std::fabs(router.CameraState().YawDegrees - 1.0F) > 1e-4F ||
        std::fabs(router.CameraState().PitchDegrees - 0.5F) > 1e-4F)
    {
        failureReason = "RMB drag did not apply expected yaw/pitch delta";
        return false;
    }

    SendMessageW(hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageW(hwnd, WM_RBUTTONUP, 0, ClientMessageLParam(408, 296));
    if (router.IsMouseCaptured() || GetCapture() == hwnd)
    {
        failureReason = "Esc did not release Win32 mouse capture";
        return false;
    }

    POINT screenPoint{400, 300};
    if (ClientToScreen(hwnd, &screenPoint) == FALSE)
    {
        failureReason = "ClientToScreen failed for wheel smoke check";
        return false;
    }
    const auto wheelWParam = static_cast<std::uintptr_t>(MAKEWPARAM(0, WHEEL_DELTA));
    SendMessageW(hwnd, WM_MOUSEWHEEL, wheelWParam, ClientMessageLParam(screenPoint.x, screenPoint.y));
    if (std::fabs(router.CameraState().VerticalFovDegrees - 57.0F) > 1e-4F)
    {
        failureReason = "wheel over viewport did not adjust FOV by expected notch";
        return false;
    }

    SendMessageW(hwnd, WM_KEYDOWN, VK_HOME, 0);
    if (!(router.CameraState() == ViewportCameraState{}))
    {
        failureReason = "Home did not reset camera defaults";
        return false;
    }

    SendMessageW(hwnd, WM_KEYDOWN, VK_F1, 0);
    const bool hiddenAfterF1 = !router.UiVisible();
    SendMessageW(hwnd, WM_KEYDOWN, VK_F1, 0);
    if (!hiddenAfterF1 || !router.UiVisible())
    {
        failureReason = "F1 did not toggle UI visibility twice";
        return false;
    }

    SendMessageW(hwnd, WM_KEYDOWN, VK_LCONTROL, 0);
    SendMessageW(hwnd, WM_KEYDOWN, 'O', 0);
    const std::uint32_t loadActions = router.ConsumeActions();
    const std::uint32_t afterLoadConsume = router.ConsumeActions();
    SendMessageW(hwnd, WM_KEYUP, VK_LCONTROL, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_RCONTROL, 0);
    SendMessageW(hwnd, WM_KEYDOWN, 'S', 0);
    const std::uint32_t saveActions = router.ConsumeActions();
    SendMessageW(hwnd, WM_KEYUP, VK_RCONTROL, 0);
    SendMessageW(hwnd, WM_KEYDOWN, 'O', 0);
    const std::uint32_t withoutCtrlActions = router.ConsumeActions();
    if (loadActions != Win32InputRouter::kActionLoadCatalog || afterLoadConsume != 0U ||
        saveActions != Win32InputRouter::kActionSaveCatalog || withoutCtrlActions != 0U)
    {
        failureReason = "Ctrl+O/Ctrl+S action emission or release tracking mismatch";
        return false;
    }
    return true;
}

Win32InputRouter::ViewportBounds ToRouterBounds(const GeneratorRect& rect) noexcept
{
    return Win32InputRouter::ViewportBounds{
        static_cast<std::int32_t>(std::lround(rect.Left)),
        static_cast<std::int32_t>(std::lround(rect.Top)),
        static_cast<std::int32_t>(std::lround(rect.Right)),
        static_cast<std::int32_t>(std::lround(rect.Bottom))};
}
}

namespace
{
enum class PendingOverwriteKind
{
    None,
    ActiveCatalog,
    CatalogPath,
    RecipePath,
    Export
};

struct PendingOverwrite
{
    PendingOverwriteKind Kind = PendingOverwriteKind::None;
    std::filesystem::path Path{};
};

const char* UiText(const char* id) noexcept
{
    const UiString* entry = FindUiString(id);
    return (entry != nullptr && entry->Text != nullptr) ? entry->Text : "";
}

std::filesystem::path NormalizedComparePath(const std::filesystem::path& path)
{
    std::error_code ec;
    const auto abs = std::filesystem::absolute(path, ec);
    return (ec ? path : abs).lexically_normal();
}

constexpr int kAsyncSmokeBlockedSeed = 720001;
constexpr int kAsyncSmokeSupersededSeed = 720002;

struct SmokeGenerationGate
{
    std::mutex Mutex;
    std::condition_variable Cv;
    bool Gate1Entered = false;
    bool ReleaseGate1 = false;
    bool Gate2Entered = false;
    bool ReleaseGate2 = false;
    std::atomic<int> ActiveWorkCalls{0};

    void ReleaseAll()
    {
        {
            std::lock_guard<std::mutex> lock(Mutex);
            ReleaseGate1 = true;
            ReleaseGate2 = true;
        }
        Cv.notify_all();
    }

    bool WaitEntered(bool firstGate, std::chrono::milliseconds timeout)
    {
        std::unique_lock<std::mutex> lock(Mutex);
        return Cv.wait_for(lock, timeout, [this, firstGate] {
            return firstGate ? Gate1Entered : Gate2Entered;
        });
    }
};

struct SmokeGateReleaseOnExit final
{
    SmokeGenerationGate* Gate = nullptr;
    ~SmokeGateReleaseOnExit()
    {
        if (Gate != nullptr)
        {
            Gate->ReleaseAll();
        }
    }
};

struct AsyncSmokeMetrics
{
    int blockedFramesRendered = 0;
    int blockedCatalogPreserved = 0;
    int editDuringRunKeptRunning = 0;
    int cancelQuiet = 0;
    int cancelLeftDraftPending = 0;
    int lateCancelPreservedCatalog = 0;
    int supersededKeptRunningOnEdit = 0;
    int displacedAndStalePublishedCount = 0;
    int newestCanonicalParity = 0;
    int newestGenerationIdleAndCompleteStatus = 0;
    int framesWhileNewestRunning = 0;
    int elapsedMsPositive = 0;
    int realSkyRestoredAfterAsync = 0;
    int shutdownJoinedBeforePersist = 0;
};
}

namespace TheStars
{
AppConfig Composition::CreateConfig() const
{
    return AppConfig{TheStars::ProductName, TheStars::Version};
}

int Composition::RunGenerator(bool smokeMode) const
{
    ScopedTempDirCleanup smokeTempCleanup;
    std::filesystem::path appDataRoot;

    if (smokeMode)
    {
        const std::wstring smokeEnv = ReadEnvWide(L"THESTARS_SMOKE_APPDATA_DIR");
        if (!smokeEnv.empty())
        {
            appDataRoot = std::filesystem::path(smokeEnv);
        }
        else
        {
            std::error_code ec;
            const auto tempBase = std::filesystem::temp_directory_path(ec) /
                                  (L"thestars_c34_smoke_" + std::to_wstring(GetCurrentProcessId()) +
                                   L"_" + std::to_wstring(GetTickCount64()));
            std::filesystem::create_directories(tempBase, ec);
            if (ec)
            {
                std::cerr << "TheStars Generator error (smokeTempDir): could not create isolated smoke temp dir\n";
                return 1;
            }
            smokeTempCleanup.Assign(tempBase);
            appDataRoot = tempBase / L"appdata";
        }
    }
    else
    {
        appDataRoot = ResolveAppDataBase();
    }

    const std::filesystem::path settingsPath = appDataRoot / L"TheStars" / L"settings.json";
    const std::filesystem::path sessionPath = appDataRoot / L"TheStars" / L"session.json";

    bool smokeVerified = false;
    int interactiveResult = 1;
    {
        ScopedComMta comMta;
        if (!comMta.Succeeded())
        {
            std::cerr << "TheStars Generator error (comInit): CoInitializeEx MTA failed [hr="
                      << static_cast<std::int64_t>(comMta.Result()) << "]\n";
            return 1;
        }

        auto windowResult = Win32Window::Create();
        if (!windowResult.HasValue())
        {
            PrintError("window.Create", windowResult.Error());
            return 1;
        }
        auto window = std::move(windowResult).Value();

        Win32InputRouter inputRouter(window->Hwnd(), window->Context());

        if (window->Context() == nullptr)
        {
            std::cerr << "TheStars Generator error (style.Context): window ImGui context is null\n";
            return 1;
        }
        const auto fontResult = LoadGeneratorFonts(*window->Context());
        if (!fontResult.HasValue())
        {
            PrintError("style.LoadFonts", fontResult.Error());
            return 1;
        }
        const GeneratorFonts fonts = fontResult.Value();
        if (const auto styleResult = ApplyGeneratorStyle(
                *window->Context(), DefaultUiScalePercent, window->DpiScale());
            !styleResult.HasValue())
        {
            PrintError("style.ApplyInitial", styleResult.Error());
            return 1;
        }

        WindowsFileSystem fileSystem;
        StrcCatalogRepository catalogRepo(fileSystem);
        JsonRecipeRepository recipeRepo(fileSystem);
        JsonSettingsRepository settingsRepo(fileSystem);
        JsonSessionRepository sessionRepo(fileSystem);
        WicImageEncoder imageEncoder(fileSystem);

        auto rendererResult = D3D11Renderer::Create(window->Device(), window->ImmediateContext());
        if (!rendererResult.HasValue())
        {
            PrintError("renderer.Create", rendererResult.Error());
            return 1;
        }
        auto renderer = std::move(rendererResult).Value();
        // Generator Performance tab policy: refresh camera-only visible star count at most every 250 ms.
        constexpr double kGeneratorVisibleCountRefreshIntervalMs = 250.0;
        if (const auto visiblePolicyResult =
                renderer->SetMinimumVisibleCountRefreshInterval(kGeneratorVisibleCountRefreshIntervalMs);
            !visiblePolicyResult.HasValue())
        {
            PrintError("renderer.SetMinimumVisibleCountRefreshInterval", visiblePolicyResult.Error());
            return 1;
        }
        RendererStatisticsSource statisticsSource(*renderer);
        D3D11CubemapRenderer cubemapAdapter(*renderer);
        ExportCoordinator exporter(cubemapAdapter, imageEncoder, recipeRepo);

        CatalogPublisher publisher;
        Win32FileDialog fileDialogs(window->Hwnd());

        DeleteCatalogFileFn deleteFile = [](const std::filesystem::path& path) -> Result<None>
        {
            std::error_code ec;
            const bool removed = std::filesystem::remove(path, ec);
            if (ec || !removed)
            {
                return Result<None>::Failure(Error{
                    ErrorCode::FileWriteFailed,
                    "Failed to delete catalog file",
                    path,
                    std::string("path"),
                    std::nullopt,
                    ec ? std::optional<std::int64_t>(static_cast<std::int64_t>(ec.value())) : std::nullopt});
            }
            return Result<None>::Success();
        };

        SmokeGenerationGate smokeGate;
        GenerationWorkFn smokeWorkFn;
        if (smokeMode)
        {
            smokeWorkFn = [&smokeGate](const GenerationRecipe& recipe, const std::atomic<bool>& cancelFlag) -> Result<Catalog> {
                struct WorkCallCountGuard final
                {
                    std::atomic<int>& Count;
                    ~WorkCallCountGuard() { Count.fetch_sub(1, std::memory_order_relaxed); }
                };
                smokeGate.ActiveWorkCalls.fetch_add(1, std::memory_order_relaxed);
                WorkCallCountGuard countGuard{smokeGate.ActiveWorkCalls};

                const int seed = recipe.Settings.Seed;
                if (seed == kAsyncSmokeBlockedSeed || seed == kAsyncSmokeSupersededSeed)
                {
                    std::unique_lock<std::mutex> lock(smokeGate.Mutex);
                    if (seed == kAsyncSmokeBlockedSeed)
                    {
                        smokeGate.Gate1Entered = true;
                        smokeGate.Cv.notify_all();
                        smokeGate.Cv.wait_for(lock, std::chrono::seconds(10), [&smokeGate] {
                            return smokeGate.ReleaseGate1;
                        });
                    }
                    else
                    {
                        smokeGate.Gate2Entered = true;
                        smokeGate.Cv.notify_all();
                        smokeGate.Cv.wait_for(lock, std::chrono::seconds(10), [&smokeGate] {
                            return smokeGate.ReleaseGate2;
                        });
                    }
                }
                return ProceduralCatalogGenerator::Generate(recipe, &cancelFlag);
            };
        }

        StandardGenerationExecutor generationExecutor(smokeWorkFn);
        GenerationJobQueue generationQueue(generationExecutor, publisher);
        GeneratorPresenter presenter(GeneratorPresenterDependencies{
            catalogRepo,
            recipeRepo,
            settingsRepo,
            sessionRepo,
            publisher,
            exporter,
            fileDialogs,
            deleteFile,
            generationQueue});
        SmokeGateReleaseOnExit smokeGateReleaseGuard{&smokeGate};

        const auto fileExists = [&fileSystem](const std::filesystem::path& p) -> bool
        {
            const auto r = fileSystem.Exists(p);
            return r.HasValue() && r.Value();
        };

        const std::filesystem::path realSkyPath = FindBundledRealSkyPath(fileSystem);
        const std::filesystem::path realSkyCompare = NormalizedComparePath(realSkyPath);

        if (fileExists(settingsPath))
        {
            if (!presenter.LoadSettings(settingsPath).HasValue())
            {
                presenter.SetApplicationSettings(ApplicationSettings{});
                presenter.DismissError();
            }
        }

        {
            GeneratorStateView initialProjector;
            GeneratorViewState initialView = initialProjector.Project(presenter);
            if (initialView.Settings.Export.OutputFolder.empty())
            {
                ExportDefaults exportDefaults = initialView.Settings.Export;
                exportDefaults.OutputFolder = ResolveDefaultExportFolder();
                presenter.SetExportOptions(exportDefaults);
            }
        }

        const bool hadPriorSession = fileExists(sessionPath);
        bool sessionRestored = false;
        if (hadPriorSession)
        {
            sessionRestored = presenter.RestoreSession(sessionPath).HasValue();
        }

        GeneratorStateView stateView;
        {
            GeneratorViewState afterSession = stateView.Project(presenter);
            if (!sessionRestored || afterSession.ActiveCatalog == nullptr)
            {
                presenter.DismissError();
                const auto fallbackLoad = presenter.LoadCatalog(realSkyPath);
                if (!fallbackLoad.HasValue())
                {
                    PrintError("bundledRealSky", fallbackLoad.Error());
                    std::cerr << UiText("error.realSkyMissing") << " path="
                              << PathToUtf8String(realSkyPath) << '\n';
                    return 1;
                }
                if (!sessionRestored)
                {
                    GeneratorViewState loadedFallback = stateView.Project(presenter);
                    if (loadedFallback.ActiveCatalog != nullptr)
                    {
                        presenter.SetRotation(loadedFallback.ActiveCatalog->Metadata().Rotation);
                    }
                }
            }
        }

        GeneratorViewState view = stateView.Project(presenter);
        std::uint32_t activeUiScalePercent = static_cast<std::uint32_t>(view.Settings.UiScale);
        float appliedDpiScale = window->DpiScale();
        auto applyUiScale = [&](std::uint32_t uiScalePercent) -> bool
        {
            const float dpiScale = window->DpiScale();
            const auto styleResult = ApplyGeneratorStyle(*window->Context(), uiScalePercent, dpiScale);
            if (!styleResult.HasValue())
            {
                PrintError("style.Apply", styleResult.Error());
                return false;
            }
            activeUiScalePercent = uiScalePercent;
            appliedDpiScale = dpiScale;
            return true;
        };
        if (!applyUiScale(activeUiScalePercent))
        {
            return 1;
        }

        presenter.SetUiVisible(view.UiVisible);
        inputRouter.SetUiVisible(view.UiVisible);
        inputRouter.SetCameraState(view.Camera);
        presenter.SetViewportCamera(inputRouter.CameraState());

        ImGuiGeneratorView viewUi(fonts, realSkyPath);
        viewUi.SetPanelWidth(static_cast<float>(view.Settings.Window.SettingsPanelWidth));

        if (!smokeMode)
        {
            const int desiredW = std::clamp(view.Settings.Window.ClientWidth, 1024, 16384);
            const int desiredH = std::clamp(view.Settings.Window.ClientHeight, 640, 16384);
            if (desiredW != static_cast<int>(window->ClientWidth()) ||
                desiredH != static_cast<int>(window->ClientHeight()))
            {
                SetClientSizePixels(window->Hwnd(), static_cast<std::uint32_t>(desiredW),
                                    static_cast<std::uint32_t>(desiredH));
                window->PumpMessages();
            }
        }

        presenter.RefreshCatalogList(realSkyPath.parent_path());
        presenter.DismissError();

        window->SetInputRouter(&inputRouter);
        {
            const float scale = window->DpiScale();
            const GeneratorLayout initialLayout = ComputeGeneratorLayout(
                static_cast<float>(window->ClientWidth()),
                static_cast<float>(window->ClientHeight()),
                MenuBarHeightPx * scale,
                StatusBarHeightPx * scale,
                viewUi.PanelWidth(),
                view.UiVisible);
            inputRouter.SetViewportBounds(ToRouterBounds(initialLayout.Viewport));
        }

        ViewportCameraState lastSyncedCamera = inputRouter.CameraState();
        bool lastSyncedUiVisible = inputRouter.UiVisible();

        std::shared_ptr<const Catalog> uploadedSnapshot;
        bool emptyCatalogUploaded = false;
        EulerDegrees uploadedRotation{};
        std::uint32_t catalogUploadCount = 0;
        std::uint32_t scopedExportTempUploads = 0;
        std::uint32_t scopedExportRestoreUploads = 0;

        auto syncCatalogUpload = [&](const GeneratorViewState& frameView) -> bool
        {
            if (frameView.ActiveCatalog != uploadedSnapshot ||
                (frameView.ActiveCatalog == nullptr && !emptyCatalogUploaded))
            {
                if (frameView.ActiveCatalog != nullptr)
                {
                    const auto setResult = renderer->SetCatalog(*frameView.ActiveCatalog);
                    if (!setResult.HasValue())
                    {
                        PrintError("renderer.SetCatalog", setResult.Error());
                        return false;
                    }
                    uploadedRotation = frameView.ActiveCatalog->Metadata().Rotation;
                    uploadedSnapshot = frameView.ActiveCatalog;
                    emptyCatalogUploaded = false;
                }
                else
                {
                    const Catalog emptyCatalog;
                    const auto setResult = renderer->SetCatalog(emptyCatalog);
                    if (!setResult.HasValue())
                    {
                        PrintError("renderer.SetCatalogEmpty", setResult.Error());
                        return false;
                    }
                    uploadedRotation = EulerDegrees{};
                    uploadedSnapshot.reset();
                    emptyCatalogUploaded = true;
                }
                ++catalogUploadCount;
            }
            return true;
        };

        std::uint32_t allocatedWidth = 0;
        std::uint32_t allocatedHeight = 0;
        RenderSettings lastValidRenderSettings{};
        GeneratorViewActions frameActions;
        PendingOverwrite pendingOverwrite;
        bool exitRequested = false;

        std::function<Result<std::filesystem::path>(const std::string&, const std::string&, const std::string&)>
            saveFileDialogFn = [&fileDialogs](const std::string& title, const std::string& filter, const std::string& suggested)
        {
            return fileDialogs.SaveFile(title, filter, suggested);
        };

        auto runExportWithRotation = [&](bool overwrite) -> Result<None>
        {
            const GeneratorViewState exportView = stateView.Project(presenter);
            if (exportView.ActiveCatalog == nullptr ||
                exportView.Rotation == exportView.ActiveCatalog->Metadata().Rotation)
            {
                return presenter.StartExport(overwrite);
            }

            const std::shared_ptr<const Catalog> priorSnapshot = uploadedSnapshot;
            const bool priorEmptyCatalog = emptyCatalogUploaded;
            const EulerDegrees priorUploadedRotation = uploadedRotation;

            {
                Catalog rotatedCatalog = BuildCatalogWithRotation(*exportView.ActiveCatalog, exportView.Rotation);
                const auto uploadResult = renderer->SetCatalog(rotatedCatalog);
                if (!uploadResult.HasValue())
                {
                    viewUi.SetExternalError(uploadResult.Error());
                    return uploadResult;
                }
            }
            ++scopedExportTempUploads;

            ScopedRendererCatalogRestore restoreGuard(*renderer, priorSnapshot, priorEmptyCatalog);
            Result<None> exportResult = presenter.StartExport(overwrite);
            restoreGuard.RestoreNow();
            ++scopedExportRestoreUploads;

            bool restoreFailed = restoreGuard.RestoreFailed();
            std::optional<Error> restoreError;
            try
            {
                restoreError = restoreGuard.RestoreError();
            }
            catch (...)
            {
                restoreFailed = true;
            }

            if (restoreFailed)
            {
                uploadedSnapshot.reset();
                emptyCatalogUploaded = false;
                Error restoreFailure = restoreError.has_value()
                    ? *restoreError
                    : Error{ErrorCode::RenderInitializationFailed,
                            "Failed to restore prior renderer catalog after export", std::nullopt,
                            std::string("exportRestoreCatalog"), std::nullopt, std::nullopt};
                PrintError("exportRestoreCatalog", restoreFailure);
                viewUi.SetExternalError(restoreFailure);
                return Result<None>::Failure(std::move(restoreFailure));
            }

            uploadedRotation = priorUploadedRotation;
            return exportResult;
        };

        auto saveOverwriteTarget = [&](PendingOverwriteKind kind, const std::filesystem::path& path, bool overwrite)
        {
            Result<None> result = Result<None>::Success();
            switch (kind)
            {
            case PendingOverwriteKind::ActiveCatalog:
                result = presenter.SaveActiveCatalog(overwrite);
                break;
            case PendingOverwriteKind::CatalogPath:
                result = presenter.SaveCatalogAs(path, overwrite);
                break;
            case PendingOverwriteKind::RecipePath:
                result = presenter.SaveRecipe(path, overwrite);
                break;
            case PendingOverwriteKind::Export:
                result = runExportWithRotation(overwrite);
                break;
            default:
                break;
            }
            return result;
        };

        auto handleCatalogTargetPath = [&](const std::filesystem::path& target)
        {
            if (fileExists(target))
            {
                pendingOverwrite = PendingOverwrite{PendingOverwriteKind::CatalogPath, target};
                viewUi.RequestSaveOverwritePrompt();
            }
            else
            {
                (void)saveOverwriteTarget(PendingOverwriteKind::CatalogPath, target, false);
            }
        };

        auto chooseSaveAsAndHandle = [&]()
        {
            const GeneratorViewState current = stateView.Project(presenter);
            if (current.ActiveCatalog == nullptr)
            {
                return;
            }
            std::string suggested = current.ActiveDisplayName.empty()
                ? std::string(UiText("catalog.defaultFileName"))
                : current.ActiveDisplayName;
            suggested += ".bin";
            auto chosen = saveFileDialogFn(UiText("catalog.saveAsTitle"), "TheStars Catalog (*.bin)|*.bin", suggested);
            if (chosen.HasValue())
            {
                handleCatalogTargetPath(chosen.Value());
            }
            else if (chosen.Error().Code != ErrorCode::Cancelled)
            {
                PrintError("saveCatalogDialog", chosen.Error());
                viewUi.SetExternalError(chosen.Error());
            }
        };

        auto applyViewActions = [&](const GeneratorViewActions& actions)
        {
            if (actions.RenderSettings.has_value())
            {
                presenter.SetRenderSettings(*actions.RenderSettings);
            }
            if (actions.GenerationSettings.has_value())
            {
                presenter.SetGenerationSettings(*actions.GenerationSettings);
            }
            if (actions.Rotation.has_value())
            {
                presenter.SetRotation(*actions.Rotation);
            }
            if (actions.ExportOptions.has_value())
            {
                presenter.SetExportOptions(*actions.ExportOptions);
            }
            if (actions.ApplicationSettings.has_value())
            {
                const auto appResult = presenter.SetApplicationSettings(*actions.ApplicationSettings);
                if (appResult.HasValue())
                {
                    const GeneratorViewState updatedView = stateView.Project(presenter);
                    viewUi.SetPanelWidth(static_cast<float>(updatedView.Settings.Window.SettingsPanelWidth));
                    const auto newScale = static_cast<std::uint32_t>(updatedView.Settings.UiScale);
                    if (newScale != activeUiScalePercent || window->DpiScale() != appliedDpiScale)
                    {
                        if (!applyUiScale(newScale))
                        {
                            viewUi.SetExternalError(Error{ErrorCode::RenderInitializationFailed,
                                                          "Failed to apply UI scale style", std::nullopt,
                                                          std::string("uiScale")});
                        }
                    }
                }
            }

            if (actions.LoadCatalogPath.has_value())
            {
                if (presenter.LoadCatalog(*actions.LoadCatalogPath).HasValue())
                {
                    const GeneratorViewState loadedView = stateView.Project(presenter);
                    if (loadedView.ActiveCatalog != nullptr)
                    {
                        presenter.SetRotation(loadedView.ActiveCatalog->Metadata().Rotation);
                    }
                }
            }

            const std::uint32_t flags = actions.Flags;
            if ((flags & kViewActionLoadCatalogDialog) != 0U)
            {
                if (presenter.LoadCatalogFromDialog().HasValue())
                {
                    const GeneratorViewState loadedView = stateView.Project(presenter);
                    if (loadedView.ActiveCatalog != nullptr)
                    {
                        presenter.SetRotation(loadedView.ActiveCatalog->Metadata().Rotation);
                    }
                }
            }
            if ((flags & kViewActionSaveCatalog) != 0U)
            {
                const GeneratorViewState current = stateView.Project(presenter);
                if (!current.ReadOnly)
                {
                    if (current.ActiveCatalogPath.empty())
                    {
                        chooseSaveAsAndHandle();
                    }
                    else if (fileExists(current.ActiveCatalogPath))
                    {
                        pendingOverwrite = PendingOverwrite{PendingOverwriteKind::ActiveCatalog, {}};
                        viewUi.RequestSaveOverwritePrompt();
                    }
                    else
                    {
                        (void)saveOverwriteTarget(PendingOverwriteKind::ActiveCatalog, {}, false);
                    }
                }
            }
            if ((flags & kViewActionSaveCatalogAs) != 0U)
            {
                chooseSaveAsAndHandle();
            }
            if ((flags & kViewActionNewProceduralSky) != 0U)
            {
                presenter.NewProceduralSky();
            }
            if ((flags & kViewActionDeleteConfirmed) != 0U)
            {
                const GeneratorViewState current = stateView.Project(presenter);
                const bool protectedBundled = current.ActiveCatalogPath.empty()
                    ? false
                    : (NormalizedComparePath(current.ActiveCatalogPath) == realSkyCompare);
                if (current.ReadOnly || protectedBundled || current.ActiveCatalogPath.empty())
                {
                    viewUi.SetExternalError(Error{
                        ErrorCode::InvalidInput,
                        "Refused to delete a protected or bundled catalog file.",
                        current.ActiveCatalogPath.empty() ? std::nullopt : std::optional<std::filesystem::path>(current.ActiveCatalogPath),
                        std::string("catalogDelete")});
                }
                else
                {
                    presenter.DeleteActiveCatalog();
                }
            }
            if ((flags & kViewActionUnlockConfirmed) != 0U)
            {
                presenter.UnlockActiveCatalog();
            }
            if ((flags & kViewActionProtectCatalog) != 0U)
            {
                presenter.ProtectActiveCatalog();
            }
            if ((flags & kViewActionLoadRecipeDialog) != 0U)
            {
                presenter.LoadRecipeFromDialog();
            }
            if ((flags & kViewActionSaveRecipeDialog) != 0U)
            {
                auto chosen = fileDialogs.SaveFile(
                    UiText("file.saveRecipe"), "JSON recipe (*.json)|*.json", "recipe.json");
                if (chosen.HasValue())
                {
                    const std::filesystem::path target = chosen.Value();
                    if (fileExists(target))
                    {
                        pendingOverwrite = PendingOverwrite{PendingOverwriteKind::RecipePath, target};
                        viewUi.RequestSaveOverwritePrompt();
                    }
                    else
                    {
                        (void)saveOverwriteTarget(PendingOverwriteKind::RecipePath, target, false);
                    }
                }
                else if (chosen.Error().Code != ErrorCode::Cancelled)
                {
                    PrintError("saveRecipeDialog", chosen.Error());
                    viewUi.SetExternalError(chosen.Error());
                }
            }
            if ((flags & kViewActionGenerate) != 0U)
            {
                presenter.Generate();
            }
            if ((flags & kViewActionCancelGeneration) != 0U)
            {
                presenter.CancelGeneration();
            }
            if ((flags & kViewActionChooseExportFolder) != 0U)
            {
                auto chosen = fileDialogs.ChooseFolder(UiText("export.outputFolder"));
                if (chosen.HasValue())
                {
                    const GeneratorViewState current = stateView.Project(presenter);
                    ExportDefaults exportOpts = current.Settings.Export;
                    exportOpts.OutputFolder = chosen.Value();
                    presenter.SetExportOptions(exportOpts);
                }
                else if (chosen.Error().Code != ErrorCode::Cancelled)
                {
                    PrintError("chooseExportFolder", chosen.Error());
                    viewUi.SetExternalError(chosen.Error());
                }
            }
            if ((flags & kViewActionOpenBrowseFolder) != 0U)
            {
                auto chosen = fileDialogs.ChooseFolder(UiText("catalog.openFolder"));
                if (chosen.HasValue())
                {
                    (void)presenter.RefreshCatalogList(chosen.Value());
                }
                else if (chosen.Error().Code != ErrorCode::Cancelled)
                {
                    PrintError("chooseBrowseFolder", chosen.Error());
                    viewUi.SetExternalError(chosen.Error());
                }
            }
            if ((flags & kViewActionStartExport) != 0U)
            {
                const Result<None> exportRun = runExportWithRotation(false);
                if (!exportRun.HasValue() && exportRun.Error().Field.has_value() &&
                    *exportRun.Error().Field == "overwrite")
                {
                    presenter.DismissError();
                    pendingOverwrite = PendingOverwrite{PendingOverwriteKind::Export, {}};
                    viewUi.RequestSaveOverwritePrompt();
                }
            }
            if ((flags & kViewActionOverwriteConfirmed) != 0U)
            {
                const PendingOverwrite target = pendingOverwrite;
                pendingOverwrite = PendingOverwrite{};
                (void)saveOverwriteTarget(target.Kind, target.Path, true);
            }
            if ((flags & kViewActionOverwriteCancelled) != 0U)
            {
                pendingOverwrite = PendingOverwrite{};
            }
            if ((flags & kViewActionDismissError) != 0U)
            {
                presenter.DismissError();
            }
            if ((flags & kViewActionToggleUiVisible) != 0U)
            {
                presenter.ToggleUiVisible();
                const GeneratorViewState toggled = stateView.Project(presenter);
                inputRouter.SetUiVisible(toggled.UiVisible);
                lastSyncedUiVisible = inputRouter.UiVisible();
            }
            if ((flags & kViewActionResetCameraView) != 0U)
            {
                inputRouter.ResetCamera();
                presenter.SetViewportCamera(inputRouter.CameraState());
                lastSyncedCamera = inputRouter.CameraState();
            }
            if ((flags & kViewActionResetStatistics) != 0U)
            {
                renderer->ResetStatistics();
            }
            if ((flags & kViewActionExitRequested) != 0U)
            {
                exitRequested = true;
            }
        };

        auto syncInputAndPresenter = [&](bool consumeShortcutActions)
        {
            GeneratorViewState syncedView = stateView.Project(presenter);
            if (inputRouter.CameraState() != lastSyncedCamera)
            {
                presenter.SetViewportCamera(inputRouter.CameraState());
                lastSyncedCamera = inputRouter.CameraState();
            }
            else if (syncedView.Camera != lastSyncedCamera)
            {
                inputRouter.SetCameraState(syncedView.Camera);
                presenter.SetViewportCamera(inputRouter.CameraState());
                lastSyncedCamera = inputRouter.CameraState();
            }

            syncedView = stateView.Project(presenter);
            if (inputRouter.UiVisible() != lastSyncedUiVisible)
            {
                presenter.SetUiVisible(inputRouter.UiVisible());
                lastSyncedUiVisible = inputRouter.UiVisible();
            }
            else if (syncedView.UiVisible != lastSyncedUiVisible)
            {
                inputRouter.SetUiVisible(syncedView.UiVisible);
                lastSyncedUiVisible = inputRouter.UiVisible();
            }

            if (consumeShortcutActions)
            {
                const std::uint32_t bits = inputRouter.ConsumeActions();
                if (bits != 0U)
                {
                    GeneratorViewActions shortcutActions;
                    if ((bits & Win32InputRouter::kActionLoadCatalog) != 0U)
                    {
                        shortcutActions.Flags |= kViewActionLoadCatalogDialog;
                    }
                    if ((bits & Win32InputRouter::kActionSaveCatalog) != 0U)
                    {
                        shortcutActions.Flags |= kViewActionSaveCatalog;
                    }
                    applyViewActions(shortcutActions);
                }
            }
        };
        (void)syncInputAndPresenter;

        auto frameOnce = [&](bool vsync) -> bool
        {
            presenter.PumpGeneration();
            GeneratorViewState frameView = stateView.Project(presenter);
            if (!syncCatalogUpload(frameView))
            {
                return false;
            }
            window->BeginFrame();
            const RenderTarget target = window->Target();
            if (!target.IsValid() || target.Width != window->ClientWidth() || target.Height != window->ClientHeight())
            {
                std::cerr << "TheStars Generator error (frameTarget): backbuffer/client geometry mismatch [target="
                          << target.Width << 'x' << target.Height << ", client="
                          << window->ClientWidth() << 'x' << window->ClientHeight() << "]\n";
                return false;
            }
            if (target.Width != allocatedWidth || target.Height != allocatedHeight)
            {
                const auto resizeResult = renderer->ResizeTarget(target.Width, target.Height);
                if (!resizeResult.HasValue())
                {
                    PrintError("renderer.ResizeTarget", resizeResult.Error());
                    return false;
                }
                allocatedWidth = target.Width;
                allocatedHeight = target.Height;
            }
            if (frameView.RenderSettingsValid)
            {
                lastValidRenderSettings = frameView.Render;
            }
            const Camera baseCamera = inputRouter.CameraState().ToCamera();
            const Camera renderCamera = BuildCompensatedCamera(baseCamera, uploadedRotation, frameView.Rotation);
            renderer->SetGpuTimingEnabled(frameView.Settings.GpuTimings);
            const auto renderResult = renderer->Render(renderCamera, lastValidRenderSettings, target);
            if (!renderResult.HasValue())
            {
                PrintError("renderer.Render", renderResult.Error());
                return false;
            }
            const RenderStatistics stats = statisticsSource.SnapshotWithCpuGeneration(
                frameView.LastGenerationElapsedMs, frameView.LastGenerationElapsedValid);
            frameActions.Clear();
            viewUi.Draw(frameView, stats, frameActions);
            const auto endResult = window->EndFrame(vsync);
            if (!endResult.HasValue())
            {
                PrintError("window.EndFrame", endResult.Error());
                return false;
            }
            inputRouter.SetViewportBounds(ToRouterBounds(viewUi.LastViewportRect()));
            applyViewActions(frameActions);
            return true;
        };

        auto savePersistenceOnExit = [&](bool isSmoke) -> bool
        {
            presenter.ShutdownGeneration();
            GeneratorViewState finalView = stateView.Project(presenter);
            ApplicationSettings settingsToSave = finalView.Settings;
            settingsToSave.Window.ClientWidth = std::clamp(
                static_cast<int>(window->ClientWidth()), 1024, 16384);
            settingsToSave.Window.ClientHeight = std::clamp(
                static_cast<int>(window->ClientHeight()), 640, 16384);
            settingsToSave.Window.SettingsPanelWidth = std::clamp(
                static_cast<int>(std::lround(viewUi.PanelWidth())), 320, 520);
            settingsToSave.UiScale = static_cast<int>(activeUiScalePercent);
            settingsToSave.Vsync = finalView.Settings.Vsync;
            if (isSmoke)
            {
                settingsToSave.Export.FaceSize = 512U;
                settingsToSave.Window.ClientWidth = 1600;
                settingsToSave.Window.ClientHeight = 900;
                settingsToSave.Window.SettingsPanelWidth = 380;
            }

            presenter.SetViewportCamera(inputRouter.CameraState());
            if (!presenter.SetApplicationSettings(settingsToSave).HasValue())
            {
                std::cerr << "TheStars Generator error (cleanExitPersistence): updated ApplicationSettings failed validation\n";
                return false;
            }

            std::error_code ec;
            const std::filesystem::path targetDir = appDataRoot / L"TheStars";
            std::filesystem::create_directories(targetDir, ec);
            if (ec)
            {
                std::cerr << "TheStars Generator error (cleanExitPersistence): failed to create settings directory "
                          << PathToUtf8String(targetDir) << " [code=" << ec.value() << "]\n";
                return false;
            }
            const auto settingsSaved = presenter.SaveSettings(settingsPath, true);
            if (!settingsSaved.HasValue())
            {
                PrintError("cleanExitSaveSettings", settingsSaved.Error());
                std::cerr << "TheStars Generator error (cleanExitPersistence): failed to persist settings.json to "
                          << PathToUtf8String(settingsPath) << '\n';
                return false;
            }
            const auto sessionSaved = presenter.SaveSession(sessionPath, true);
            if (!sessionSaved.HasValue())
            {
                PrintError("cleanExitSaveSession", sessionSaved.Error());
                std::cerr << "TheStars Generator error (cleanExitPersistence): failed to persist session.json to "
                          << PathToUtf8String(sessionPath) << '\n';
                return false;
            }
            return true;
        };

        if (!smokeMode)
        {
            bool cleanExit = false;
            while (!exitRequested)
            {
                if (!window->PumpMessages())
                {
                    cleanExit = true;
                    break;
                }
                syncInputAndPresenter(true);
                if (exitRequested)
                {
                    cleanExit = true;
                    break;
                }
                const GeneratorViewState preFrameView = stateView.Project(presenter);
                if (window->DpiScale() != appliedDpiScale)
                {
                    if (!applyUiScale(preFrameView.Settings.UiScale))
                    {
                        presenter.ShutdownGeneration();
                        return 1;
                    }
                }
                if (!frameOnce(preFrameView.Settings.Vsync))
                {
                    presenter.ShutdownGeneration();
                    return 1;
                }
            }
            if (cleanExit || exitRequested)
            {
                if (!savePersistenceOnExit(false))
                {
                    window->SetInputRouter(nullptr);
                    renderer.reset();
                    window->Shutdown();
                    return 1;
                }
                window->SetInputRouter(nullptr);
                renderer.reset();
                window->Shutdown();
                interactiveResult = 0;
            }
        }
        else
        {
            std::string failureReason;
            if (!VerifyInitialWindowProperties(*window, failureReason))
            {
                std::cerr << "TheStars Generator error (smokeInitial): " << failureReason << '\n';
                return 1;
            }

            const bool hadPriorSettings = fileExists(settingsPath);
            {
                GeneratorViewState startSmokeView = stateView.Project(presenter);
                if (startSmokeView.ActiveCatalog == nullptr || startSmokeView.ActiveStarCount != 109400U)
                {
                    std::cerr << "TheStars Generator error (smokeRealSky): expected 109400 real-sky stars [count="
                              << startSmokeView.ActiveStarCount << "]\n";
                    return 1;
                }
                if (hadPriorSettings && startSmokeView.Settings.Export.FaceSize != 512U)
                {
                    std::cerr << "TheStars Generator error (smokeSettingsRestore): expected restored export.faceSize=512 [got="
                              << startSmokeView.Settings.Export.FaceSize << "]\n";
                    return 1;
                }
                if (hadPriorSession)
                {
                    if (!sessionRestored || !(startSmokeView.Camera == kSmokeSessionCamera))
                    {
                        std::cerr << "TheStars Generator error (smokeSessionRestore): restored camera mismatch on pass 2\n";
                        return 1;
                    }
                }

                presenter.SetUiVisible(true);
                inputRouter.SetUiVisible(true);
                lastSyncedUiVisible = true;
                if (!applyUiScale(DefaultUiScalePercent))
                {
                    return 1;
                }
            }

            int framesRendered = 0;
            viewUi.SelectTab(GeneratorViewTab::Starfield);
            if (!frameOnce(false))
            {
                return 1;
            }
            ++framesRendered;

            if (!SetClientSizePixels(window->Hwnd(), 800U, 500U))
            {
                std::cerr << "TheStars Generator error (smokeMinResize): SetWindowPos below min failed\n";
                return 1;
            }
            window->PumpMessages();
            if (window->ClientWidth() < Win32Window::MinClientWidth ||
                window->ClientHeight() < Win32Window::MinClientHeight)
            {
                std::cerr << "TheStars Generator error (smokeMinSize): minimum not enforced [client="
                          << window->ClientWidth() << 'x' << window->ClientHeight() << "]\n";
                return 1;
            }

            viewUi.SelectTab(GeneratorViewTab::Export);
            if (!frameOnce(false))
            {
                return 1;
            }
            ++framesRendered;

            if (!SetClientSizePixels(window->Hwnd(), 1200U, 700U))
            {
                std::cerr << "TheStars Generator error (smokeMidResize): SetWindowPos 1200x700 failed\n";
                return 1;
            }
            window->PumpMessages();
            if (window->ClientWidth() != 1200U || window->ClientHeight() != 700U)
            {
                std::cerr << "TheStars Generator error (smokeMidResize): client size mismatch [client="
                          << window->ClientWidth() << 'x' << window->ClientHeight() << "]\n";
                return 1;
            }

            viewUi.SelectTab(GeneratorViewTab::Performance);
            if (!frameOnce(false))
            {
                return 1;
            }
            ++framesRendered;

            if (!SetClientSizePixels(window->Hwnd(), Win32Window::DefaultClientWidth, Win32Window::DefaultClientHeight))
            {
                std::cerr << "TheStars Generator error (smokeRestoreResize): SetWindowPos 1600x900 failed\n";
                return 1;
            }
            window->PumpMessages();
            if (window->ClientWidth() != Win32Window::DefaultClientWidth ||
                window->ClientHeight() != Win32Window::DefaultClientHeight)
            {
                std::cerr << "TheStars Generator error (smokeRestoreResize): client size mismatch [client="
                          << window->ClientWidth() << 'x' << window->ClientHeight() << "]\n";
                return 1;
            }

            viewUi.SelectTab(GeneratorViewTab::Starfield);
            if (!applyUiScale(DefaultUiScalePercent) || !frameOnce(false))
            {
                return 1;
            }
            ++framesRendered;
            const std::uint32_t deviceRefsAfterFrame4 = QueryComRefCount(window->Device());
            const std::uint32_t contextRefsAfterFrame4 = QueryComRefCount(window->ImmediateContext());
            const std::uint32_t uploadsAfterFrame4 = catalogUploadCount;

            if (!applyUiScale(DefaultUiScalePercent) || !frameOnce(false))
            {
                return 1;
            }
            ++framesRendered;
            const std::uint32_t deviceRefsAfterFrame5 = QueryComRefCount(window->Device());
            const std::uint32_t contextRefsAfterFrame5 = QueryComRefCount(window->ImmediateContext());

            const GeneratorRect lastVp = viewUi.LastViewportRect();
            if (framesRendered != kSmokeFrameCount ||
                window->ClientWidth() != Win32Window::DefaultClientWidth ||
                window->ClientHeight() != Win32Window::DefaultClientHeight ||
                window->Target().Width != Win32Window::DefaultClientWidth ||
                window->Target().Height != Win32Window::DefaultClientHeight ||
                viewUi.ActiveTab() != GeneratorViewTab::Starfield)
            {
                std::cerr << "TheStars Generator error (smokeFinalGeometry): frames=" << framesRendered << '\n';
                return 1;
            }
            if (lastVp.Left != 0.0F || std::fabs(lastVp.Right - 1220.0F) > 1.0F || lastVp.Right <= lastVp.Left)
            {
                std::cerr << "TheStars Generator error (smokePanelBounds): unexpected panel-aware viewport rect\n";
                return 1;
            }
            if (deviceRefsAfterFrame4 != deviceRefsAfterFrame5 ||
                contextRefsAfterFrame4 != contextRefsAfterFrame5)
            {
                std::cerr << "TheStars Generator error (smokeComRefs): device/context COM refs changed across steady frames\n";
                return 1;
            }
            if (catalogUploadCount != uploadsAfterFrame4 || catalogUploadCount != 1U)
            {
                std::cerr << "TheStars Generator error (smokeCatalogUploads): catalog uploaded more than once [count="
                          << catalogUploadCount << "]\n";
                return 1;
            }

            if (!VerifySmokeInputRouting(*window, inputRouter, failureReason))
            {
                std::cerr << "TheStars Generator error (smokeInputRouting): " << failureReason << '\n';
                return 1;
            }
            presenter.SetUiVisible(true);
            inputRouter.SetUiVisible(true);
            lastSyncedUiVisible = true;

            inputRouter.SetCameraState(kSmokeSessionCamera);
            presenter.SetViewportCamera(kSmokeSessionCamera);
            lastSyncedCamera = kSmokeSessionCamera;
            if (!frameOnce(false) || !frameOnce(false))
            {
                return 1;
            }

            const GeneratorLayout finalLayout = ComputeGeneratorLayout(
                static_cast<float>(window->ClientWidth()),
                static_cast<float>(window->ClientHeight()),
                lastVp.Top,
                static_cast<float>(window->ClientHeight()) - lastVp.Bottom,
                viewUi.PanelWidth(),
                true);

            std::vector<std::uint8_t> capturePixels;
            const auto skyStats = ReadBackBackbuffer(
                window->Device(), window->ImmediateContext(), window->SwapChain(), finalLayout, &capturePixels);
            if (!skyStats.HasValue())
            {
                PrintError("smokeSkyReadback", skyStats.Error());
                return 1;
            }
            if (skyStats.Value().ViewportNonBlackPixels == 0U || skyStats.Value().PanelNonBlackPixels == 0U)
            {
                std::cerr << "TheStars Generator error (smokeSkyNonBackground): viewportNonBlack="
                          << skyStats.Value().ViewportNonBlackPixels
                          << " panelNonBlack=" << skyStats.Value().PanelNonBlackPixels << '\n';
                return 1;
            }

            const std::wstring previewEnv = ReadEnvWide(L"THESTARS_PREVIEW_BMP_PATH");
            if (!previewEnv.empty())
            {
                const auto bmpResult = WriteTopDown32Bmp(
                    std::filesystem::path(previewEnv),
                    capturePixels,
                    skyStats.Value().Width,
                    skyStats.Value().Height);
                if (!bmpResult.HasValue())
                {
                    PrintError("smokePreviewBmp", bmpResult.Error());
                    return 1;
                }
            }

            struct ReviewSelfCheckMetrics
            {
                int rotationFrameUploadsAdded = -1;
                int tempExportUploads = -1;
                int exportRestoreUploads = -1;
                std::uint64_t requestedMismatchBytes = 1;
                std::uint64_t bakedMismatchBytes = 0;
                int rendererRestoredBitExact = 0;
                int postExportFrameWithoutReupload = 0;
                int exportOverwriteConfirmRestored = 0;
                int unsavedDialogCallsBeforeConfirm = 0;
                int unsavedDialogCallsAfterConfirm = 0;
                int unsavedBytesUnchangedBeforeConfirm = 0;
                int unsavedPendingKindCatalogPath = 0;
                int unsavedOverwrittenAfterConfirm = 0;
                int unsavedCancelPreservedPriorBytes = 0;
                int unsavedNativeDialogCancelClean = 0;
                int postChecksStateRestored = 0;
            } reviewMetrics;

            bool reviewSelfChecksPassed = false;
            {
                std::error_code tempEc;
                const auto reviewBase = std::filesystem::temp_directory_path(tempEc) /
                                        (L"thestars_c34_review_" + std::to_wstring(GetCurrentProcessId()) +
                                         L"_" + std::to_wstring(GetTickCount64()));
                std::filesystem::create_directories(reviewBase, tempEc);
                if (tempEc)
                {
                    std::cerr << "TheStars Generator error (reviewSelfChecks): failed to create review temp dir\n";
                    return 1;
                }
                ScopedTempDirCleanup reviewDirCleanup;
                reviewDirCleanup.Assign(reviewBase);

                const GeneratorViewState preCheckView = stateView.Project(presenter);
                const EulerDegrees savedViewRotation = preCheckView.Rotation;
                const GenerationSettings savedGenSettings = preCheckView.Recipe.Settings;
                const ApplicationSettings savedAppSettings = preCheckView.Settings;
                const std::shared_ptr<const Catalog> originalActive = preCheckView.ActiveCatalog;
                if (originalActive == nullptr)
                {
                    std::cerr << "TheStars Generator error (reviewExportRotation): no active catalog for review checks\n";
                    return 1;
                }

                const EulerDegrees requestedRotation{42.0F, 17.0F, 63.0F};
                presenter.SetRotation(requestedRotation);
                const std::uint32_t uploadsBeforeRotationFrame = catalogUploadCount;
                if (!frameOnce(false))
                {
                    return 1;
                }
                reviewMetrics.rotationFrameUploadsAdded =
                    static_cast<int>(catalogUploadCount) - static_cast<int>(uploadsBeforeRotationFrame);

                constexpr std::uint32_t kFacePx = 256U;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> refTex;
                Microsoft::WRL::ComPtr<ID3D11RenderTargetView> refRtv;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> refStaging;
                {
                    D3D11_TEXTURE2D_DESC desc{};
                    desc.Width = kFacePx;
                    desc.Height = kFacePx;
                    desc.MipLevels = 1U;
                    desc.ArraySize = 1U;
                    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
                    desc.SampleDesc.Count = 1U;
                    desc.Usage = D3D11_USAGE_DEFAULT;
                    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
                    const HRESULT texHr = window->Device()->CreateTexture2D(&desc, nullptr, refTex.GetAddressOf());
                    if (FAILED(texHr))
                    {
                        std::cerr << "TheStars Generator error (reviewRefTexture): CreateTexture2D hr=" << texHr << '\n';
                        return 1;
                    }
                    if (FAILED(window->Device()->CreateRenderTargetView(refTex.Get(), nullptr, refRtv.GetAddressOf())))
                    {
                        std::cerr << "TheStars Generator error (reviewRefTexture): CreateRenderTargetView failed\n";
                        return 1;
                    }
                    D3D11_TEXTURE2D_DESC stagingDesc = desc;
                    stagingDesc.Usage = D3D11_USAGE_STAGING;
                    stagingDesc.BindFlags = 0;
                    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                    if (FAILED(window->Device()->CreateTexture2D(&stagingDesc, nullptr, refStaging.GetAddressOf())))
                    {
                        std::cerr << "TheStars Generator error (reviewRefTexture): staging CreateTexture2D failed\n";
                        return 1;
                    }
                }

                auto renderSquareFloats = [&](bool resizeFirst, std::vector<float>& outPixels) -> bool
                {
                    if (resizeFirst && !renderer->ResizeTarget(kFacePx, kFacePx).HasValue())
                    {
                        return false;
                    }
                    const float clearColor[4] = {0.0F, 0.0F, 0.0F, 1.0F};
                    window->ImmediateContext()->OMSetRenderTargets(0, nullptr, nullptr);
                    window->ImmediateContext()->ClearRenderTargetView(refRtv.Get(), clearColor);
                    Camera faceCamera{};
                    faceCamera.Right = Vector3{0.0F, 0.0F, -1.0F};
                    faceCamera.Up = Vector3{0.0F, 1.0F, 0.0F};
                    faceCamera.Forward = Vector3{1.0F, 0.0F, 0.0F};
                    faceCamera.VerticalFovRadians = std::numbers::pi_v<float> * 0.5F;
                    const RenderTarget faceTarget{refRtv.Get(), kFacePx, kFacePx};
                    if (!renderer->Render(faceCamera, preCheckView.Render, faceTarget).HasValue())
                    {
                        return false;
                    }
                    window->ImmediateContext()->CopyResource(refStaging.Get(), refTex.Get());
                    D3D11_MAPPED_SUBRESOURCE mapped{};
                    if (FAILED(window->ImmediateContext()->Map(refStaging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
                    {
                        return false;
                    }
                    outPixels.resize(static_cast<std::size_t>(kFacePx) * kFacePx * 4U);
                    for (std::uint32_t y = 0; y < kFacePx; ++y)
                    {
                        const auto* src = reinterpret_cast<const float*>(
                            static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch);
                        std::copy_n(src, static_cast<std::size_t>(kFacePx) * 4U,
                                    outPixels.data() + static_cast<std::size_t>(y) * kFacePx * 4U);
                    }
                    window->ImmediateContext()->Unmap(refStaging.Get(), 0);
                    return true;
                };

                std::vector<float> reqRefFloat;
                std::vector<float> preExportOrigFloat;
                std::vector<float> postExportOrigFloat;
                {
                    Catalog reqRotatedCatalog = BuildCatalogWithRotation(*originalActive, requestedRotation);
                    if (!renderer->SetCatalog(reqRotatedCatalog).HasValue() || !renderSquareFloats(true, reqRefFloat))
                    {
                        std::cerr << "TheStars Generator error (reviewExportRotation): requested-rotation reference render failed\n";
                        return 1;
                    }
                }
                if (!renderer->SetCatalog(*originalActive).HasValue() || !renderSquareFloats(true, preExportOrigFloat))
                {
                    std::cerr << "TheStars Generator error (reviewExportRotation): baked-rotation reference render failed\n";
                    return 1;
                }

                const std::uint32_t uploadsBeforeScopedExport = catalogUploadCount;
                const std::uint32_t tempBefore = scopedExportTempUploads;
                const std::uint32_t restoreBefore = scopedExportRestoreUploads;
                {
                    ExportDefaults exportOpts = stateView.Project(presenter).Settings.Export;
                    exportOpts.FaceSize = kFacePx;
                    exportOpts.IncludeRecipe = false;
                    exportOpts.OutputFolder = reviewBase / L"export";
                    if (!presenter.SetExportOptions(exportOpts).HasValue())
                    {
                        std::cerr << "TheStars Generator error (reviewExportRotation): SetExportOptions failed\n";
                        return 1;
                    }
                }

                const Result<None> scopedExportResult = runExportWithRotation(true);
                reviewMetrics.tempExportUploads =
                    static_cast<int>(scopedExportTempUploads) - static_cast<int>(tempBefore);
                reviewMetrics.exportRestoreUploads =
                    static_cast<int>(scopedExportRestoreUploads) - static_cast<int>(restoreBefore);

                if (!scopedExportResult.HasValue())
                {
                    PrintError("reviewScopedExport", scopedExportResult.Error());
                    return 1;
                }

                if (!renderSquareFloats(false, postExportOrigFloat))
                {
                    std::cerr << "TheStars Generator error (reviewExportRotation): post-export render failed\n";
                    return 1;
                }
                reviewMetrics.rendererRestoredBitExact = (postExportOrigFloat == preExportOrigFloat) ? 1 : 0;

                std::filesystem::path pxPngPath;
                int pngCount = 0;
                std::error_code dirEc;
                for (const auto& entry : std::filesystem::directory_iterator(reviewBase / L"export", dirEc))
                {
                    if (entry.is_regular_file() && entry.path().extension() == L".png")
                    {
                        ++pngCount;
                        const std::wstring name = entry.path().filename().wstring();
                        if (name.size() >= 7U && name.compare(name.size() - 7U, 7U, L"_PX.png") == 0)
                        {
                            pxPngPath = entry.path();
                        }
                    }
                }
                std::uint32_t decodedW = 0;
                std::uint32_t decodedH = 0;
                auto decodedPng = pxPngPath.empty()
                    ? Result<std::vector<std::uint8_t>>::Failure(Error{ErrorCode::ReadbackFailed, "PX PNG not found"})
                    : DecodePngRgba8Bytes(pxPngPath, decodedW, decodedH);
                if (!decodedPng.HasValue() || decodedW != kFacePx || decodedH != kFacePx)
                {
                    std::cerr << "TheStars Generator error (reviewExportRotation): exported PX PNG missing or decode failed\n";
                    return 1;
                }
                const std::vector<std::uint8_t> reqRefBytes = FloatsToRgba8(reqRefFloat);
                const std::vector<std::uint8_t> bakedRefBytes = FloatsToRgba8(preExportOrigFloat);
                reviewMetrics.requestedMismatchBytes = static_cast<std::uint64_t>(
                    CountByteMismatches(decodedPng.Value(), reqRefBytes));
                reviewMetrics.bakedMismatchBytes = static_cast<std::uint64_t>(
                    CountByteMismatches(decodedPng.Value(), bakedRefBytes));

                allocatedWidth = 0;
                allocatedHeight = 0;
                if (!frameOnce(false))
                {
                    return 1;
                }
                reviewMetrics.postExportFrameWithoutReupload =
                    (catalogUploadCount == uploadsBeforeScopedExport) ? 1 : 0;

                {
                    const std::uint32_t tempBeforeConfirmExport = scopedExportTempUploads;
                    const std::uint32_t restoreBeforeConfirmExport = scopedExportRestoreUploads;
                    GeneratorViewActions startExistingExport;
                    startExistingExport.Flags = kViewActionStartExport;
                    applyViewActions(startExistingExport);
                    const bool pendingExportPromptSet =
                        (pendingOverwrite.Kind == PendingOverwriteKind::Export) &&
                        !stateView.Project(presenter).LastError.has_value() &&
                        (scopedExportTempUploads - tempBeforeConfirmExport == 1U) &&
                        (scopedExportRestoreUploads - restoreBeforeConfirmExport == 1U);

                    GeneratorViewActions confirmExistingExport;
                    confirmExistingExport.Flags = kViewActionOverwriteConfirmed;
                    applyViewActions(confirmExistingExport);
                    const bool confirmExportCompleted =
                        (stateView.Project(presenter).Export == ExportJobState::Complete) &&
                        pendingOverwrite.Kind == PendingOverwriteKind::None &&
                        (scopedExportTempUploads - tempBeforeConfirmExport == 2U) &&
                        (scopedExportRestoreUploads - restoreBeforeConfirmExport == 2U);

                    std::vector<float> afterConfirmExportFloat;
                    allocatedWidth = 0;
                    allocatedHeight = 0;
                    const bool postConfirmRenderOk = renderSquareFloats(true, afterConfirmExportFloat);
                    if (!postConfirmRenderOk || !frameOnce(false))
                    {
                        std::cerr << "TheStars Generator error (reviewExportConfirm): post-confirm viewport render failed\n";
                        return 1;
                    }
                    reviewMetrics.exportOverwriteConfirmRestored =
                        (pendingExportPromptSet && confirmExportCompleted &&
                         afterConfirmExportFloat == preExportOrigFloat) ? 1 : 0;
                    allocatedWidth = 0;
                    allocatedHeight = 0;
                }

                if (!presenter.NewProceduralSky().HasValue())
                {
                    std::cerr << "TheStars Generator error (reviewUnsavedSave): NewProceduralSky failed\n";
                    return 1;
                }
                GenerationSettings smallGen = stateView.Project(presenter).Recipe.Settings;
                smallGen.Count = 2000;
                smallGen.HeroCount = 16;
                presenter.SetGenerationSettings(smallGen);
                if (!presenter.Generate().HasValue())
                {
                    std::cerr << "TheStars Generator error (reviewUnsavedSave): async Generate submission failed\n";
                    return 1;
                }
                const auto reviewGenDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
                while (stateView.Project(presenter).Generation == GenerationState::Running &&
                       std::chrono::steady_clock::now() < reviewGenDeadline)
                {
                    window->PumpMessages();
                    if (!frameOnce(false))
                    {
                        return 1;
                    }
                }
                const GeneratorViewState generatedView = stateView.Project(presenter);
                const std::shared_ptr<const Catalog> generatedSnapshot = generatedView.ActiveCatalog;
                if (generatedSnapshot == nullptr || generatedView.ActiveStarCount != 2000U ||
                    !generatedView.ActiveCatalogPath.empty())
                {
                    std::cerr << "TheStars Generator error (reviewUnsavedSave): expected unsaved 2000-star generated catalog\n";
                    return 1;
                }

                const std::filesystem::path targetExisting = reviewBase / L"existing_target.bin";
                const std::vector<std::uint8_t> sentinelA(256U, 0x5AU);
                {
                    std::ofstream f(targetExisting, std::ios::binary | std::ios::trunc);
                    f.write(reinterpret_cast<const char*>(sentinelA.data()), static_cast<std::streamsize>(sentinelA.size()));
                }

                int scriptedDialogCalls = 0;
                std::filesystem::path scriptedPath = targetExisting;
                bool scriptedCancelMode = false;
                auto scriptedSaveDialog = [&](const std::string&, const std::string&, const std::string&)
                    -> Result<std::filesystem::path>
                {
                    ++scriptedDialogCalls;
                    if (scriptedCancelMode)
                    {
                        return Result<std::filesystem::path>::Failure(
                            Error{ErrorCode::Cancelled, "scripted user cancel", std::nullopt, std::string("dialog")});
                    }
                    return Result<std::filesystem::path>::Success(scriptedPath);
                };
                saveFileDialogFn = scriptedSaveDialog;

                GeneratorViewActions saveAction;
                saveAction.Flags = kViewActionSaveCatalog;
                applyViewActions(saveAction);
                reviewMetrics.unsavedDialogCallsBeforeConfirm = scriptedDialogCalls;

                auto readRawFile = [](const std::filesystem::path& p) -> std::vector<std::uint8_t>
                {
                    std::ifstream in(p, std::ios::binary);
                    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                };
                bool stillSentinelBeforeConfirm = (readRawFile(targetExisting) == sentinelA);
                if (!frameOnce(false))
                {
                    return 1;
                }
                stillSentinelBeforeConfirm = stillSentinelBeforeConfirm && (readRawFile(targetExisting) == sentinelA);
                reviewMetrics.unsavedBytesUnchangedBeforeConfirm = stillSentinelBeforeConfirm ? 1 : 0;
                reviewMetrics.unsavedPendingKindCatalogPath =
                    (pendingOverwrite.Kind == PendingOverwriteKind::CatalogPath &&
                     pendingOverwrite.Path == targetExisting) ? 1 : 0;

                GeneratorViewActions confirmAction;
                confirmAction.Flags = kViewActionOverwriteConfirmed;
                applyViewActions(confirmAction);
                reviewMetrics.unsavedDialogCallsAfterConfirm = scriptedDialogCalls;

                const auto loadedSaved = catalogRepo.Load(targetExisting);
                const bool bytesReplaced = (readRawFile(targetExisting) != sentinelA);
                reviewMetrics.unsavedOverwrittenAfterConfirm =
                    (bytesReplaced && loadedSaved.HasValue() && loadedSaved.Value().Size() == 2000U &&
                     loadedSaved.Value().Stars() == generatedSnapshot->Stars() &&
                     stateView.Project(presenter).ActiveCatalogPath == targetExisting) ? 1 : 0;

                const std::filesystem::path cancelTarget = reviewBase / L"cancel_existing.bin";
                const std::vector<std::uint8_t> sentinelB(128U, 0x3CU);
                {
                    std::ofstream f(cancelTarget, std::ios::binary | std::ios::trunc);
                    f.write(reinterpret_cast<const char*>(sentinelB.data()), static_cast<std::streamsize>(sentinelB.size()));
                }
                scriptedPath = cancelTarget;
                GeneratorViewActions saveAsAction;
                saveAsAction.Flags = kViewActionSaveCatalogAs;
                applyViewActions(saveAsAction);
                const bool cancelPendingSet =
                    pendingOverwrite.Kind == PendingOverwriteKind::CatalogPath && pendingOverwrite.Path == cancelTarget;
                GeneratorViewActions cancelModalAction;
                cancelModalAction.Flags = kViewActionOverwriteCancelled;
                applyViewActions(cancelModalAction);
                reviewMetrics.unsavedCancelPreservedPriorBytes =
                    (cancelPendingSet && readRawFile(cancelTarget) == sentinelB &&
                     pendingOverwrite.Kind == PendingOverwriteKind::None &&
                     stateView.Project(presenter).ActiveCatalogPath == targetExisting) ? 1 : 0;

                scriptedCancelMode = true;
                applyViewActions(saveAsAction);
                reviewMetrics.unsavedNativeDialogCancelClean =
                    (pendingOverwrite.Kind == PendingOverwriteKind::None &&
                     readRawFile(cancelTarget) == sentinelB &&
                     !stateView.Project(presenter).LastError.has_value()) ? 1 : 0;

                saveFileDialogFn = [&fileDialogs](const std::string& title, const std::string& filter, const std::string& suggested)
                {
                    return fileDialogs.SaveFile(title, filter, suggested);
                };
                scriptedCancelMode = false;

                bool restoredOk = true;
                restoredOk = presenter.SetGenerationSettings(savedGenSettings).HasValue() && restoredOk;
                restoredOk = presenter.LoadCatalog(realSkyPath).HasValue() && restoredOk;
                presenter.SetRotation(savedViewRotation);
                restoredOk = presenter.SetApplicationSettings(savedAppSettings).HasValue() && restoredOk;
                presenter.DismissError();
                presenter.SetUiVisible(true);
                inputRouter.SetUiVisible(true);
                lastSyncedUiVisible = true;
                inputRouter.SetCameraState(kSmokeSessionCamera);
                presenter.SetViewportCamera(kSmokeSessionCamera);
                lastSyncedCamera = kSmokeSessionCamera;
                if (!restoredOk || !frameOnce(false))
                {
                    std::cerr << "TheStars Generator error (reviewSelfChecks): failed to restore post-check presenter state\n";
                    return 1;
                }
                reviewMetrics.postChecksStateRestored = 1;

                reviewSelfChecksPassed =
                    reviewMetrics.rotationFrameUploadsAdded == 0 &&
                    reviewMetrics.tempExportUploads == 1 &&
                    reviewMetrics.exportRestoreUploads == 1 &&
                    reviewMetrics.requestedMismatchBytes == 0 &&
                    reviewMetrics.bakedMismatchBytes > 0 &&
                    reviewMetrics.rendererRestoredBitExact == 1 &&
                    reviewMetrics.postExportFrameWithoutReupload == 1 &&
                    reviewMetrics.exportOverwriteConfirmRestored == 1 &&
                    reviewMetrics.unsavedDialogCallsBeforeConfirm == 1 &&
                    reviewMetrics.unsavedDialogCallsAfterConfirm == 1 &&
                    reviewMetrics.unsavedBytesUnchangedBeforeConfirm == 1 &&
                    reviewMetrics.unsavedPendingKindCatalogPath == 1 &&
                    reviewMetrics.unsavedOverwrittenAfterConfirm == 1 &&
                    reviewMetrics.unsavedCancelPreservedPriorBytes == 1 &&
                    reviewMetrics.unsavedNativeDialogCancelClean == 1 &&
                    reviewMetrics.postChecksStateRestored == 1;
            }

            if (!reviewSelfChecksPassed)
            {
                std::cerr << "TheStars Generator error (reviewSelfChecks): one or more review verification checks failed\n";
                return 1;
            }

            AsyncSmokeMetrics asyncMetrics;
            bool asyncSmokeOk = true;
            {
                const GeneratorViewState preAsyncView = stateView.Project(presenter);
                const GenerationSettings savedAsyncGenSettings = preAsyncView.Recipe.Settings;
                const EulerDegrees savedAsyncRotation = preAsyncView.Rotation;
                const ApplicationSettings savedAsyncAppSettings = preAsyncView.Settings;
                const std::shared_ptr<const Catalog> priorSkyBeforeAsync = preAsyncView.ActiveCatalog;
                if (priorSkyBeforeAsync == nullptr || priorSkyBeforeAsync->Size() != 109400U)
                {
                    std::cerr << "TheStars Generator error (asyncSmokeSetup): expected real sky active before async checks\n";
                    return 1;
                }

                presenter.NewProceduralSky();
                GenerationSettings blockedSettings = preAsyncView.Recipe.Settings;
                blockedSettings.Seed = kAsyncSmokeBlockedSeed;
                blockedSettings.Count = 100000;
                blockedSettings.HeroCount = 128;
                presenter.SetGenerationSettings(blockedSettings);
                if (!presenter.Generate().HasValue() || !smokeGate.WaitEntered(true, std::chrono::seconds(5)))
                {
                    std::cerr << "TheStars Generator error (asyncSmokeBlocked): gated job did not enter on worker\n";
                    return 1;
                }

                bool blockedStateHeld = true;
                for (int frameIndex = 0; frameIndex < 12; ++frameIndex)
                {
                    window->PumpMessages();
                    if (!frameOnce(false))
                    {
                        return 1;
                    }
                    const GeneratorViewState blockedView = stateView.Project(presenter);
                    ++asyncMetrics.blockedFramesRendered;
                    if (blockedView.Generation != GenerationState::Running ||
                        blockedView.ActiveCatalog != priorSkyBeforeAsync ||
                        !blockedView.CanGenerate || !blockedView.CanCancel ||
                        blockedView.StatusStringId != "generation.generating")
                    {
                        blockedStateHeld = false;
                    }
                }
                asyncMetrics.blockedCatalogPreserved = blockedStateHeld ? 1 : 0;

                GenerationSettings editedWhileBlocked = blockedSettings;
                editedWhileBlocked.Seed = 720010;
                presenter.SetGenerationSettings(editedWhileBlocked);
                const GeneratorViewState editedBlockedView = stateView.Project(presenter);
                asyncMetrics.editDuringRunKeptRunning =
                    (editedBlockedView.Generation == GenerationState::Running &&
                     editedBlockedView.Recipe.Settings.Seed == 720010 &&
                     editedBlockedView.ActiveCatalog == priorSkyBeforeAsync) ? 1 : 0;

                if (!presenter.CancelGeneration().HasValue())
                {
                    asyncSmokeOk = false;
                }
                const GeneratorViewState cancelledView = stateView.Project(presenter);
                asyncMetrics.cancelQuiet =
                    (!cancelledView.LastError.has_value() &&
                     cancelledView.StatusStringId == "status.generationCancelled" &&
                     !cancelledView.CanCancel) ? 1 : 0;
                asyncMetrics.cancelLeftDraftPending =
                    (cancelledView.Generation == GenerationState::Pending && cancelledView.GenerationPending) ? 1 : 0;

                smokeGate.ReleaseAll();
                for (int settle = 0; settle < 6; ++settle)
                {
                    window->PumpMessages();
                    if (!frameOnce(false))
                    {
                        return 1;
                    }
                }
                const GeneratorViewState afterLateCancelView = stateView.Project(presenter);
                asyncMetrics.lateCancelPreservedCatalog =
                    (afterLateCancelView.ActiveCatalog == priorSkyBeforeAsync &&
                     afterLateCancelView.StatusStringId == "status.generationCancelled" &&
                     !afterLateCancelView.LastError.has_value() &&
                     smokeGate.ActiveWorkCalls.load(std::memory_order_acquire) == 0) ? 1 : 0;

                const int supersededSeedA = kAsyncSmokeSupersededSeed;
                const int displacedSeedB = 720003;
                GenerationRecipe recipeA2 = GenerationRecipe{};
                recipeA2.Settings.Seed = supersededSeedA;
                recipeA2.Settings.Count = 100000;
                recipeA2.Settings.HeroCount = 128;
                GenerationRecipe recipeB = recipeA2;
                recipeB.Settings.Seed = displacedSeedB;
                recipeB.Settings.Count = 70000;
                GenerationRecipe recipeC = recipeA2;
                recipeC.Settings.Seed = 720004;
                recipeC.Settings.Count = 100000;
                recipeC.Settings.HeroCount = 256;
                const auto directC = ProceduralCatalogGenerator::Generate(recipeC);

                presenter.SetGenerationSettings(recipeA2.Settings);
                if (!presenter.Generate().HasValue() || !smokeGate.WaitEntered(false, std::chrono::seconds(5)))
                {
                    std::cerr << "TheStars Generator error (asyncSmokeSupersede): gated A2 job did not enter on worker\n";
                    return 1;
                }
                presenter.SetGenerationSettings(recipeB.Settings);
                const bool bEditKeptRunning = stateView.Project(presenter).Generation == GenerationState::Running;
                const bool bAccepted = presenter.Generate().HasValue();
                presenter.SetGenerationSettings(recipeC.Settings);
                const bool cEditKeptRunning = stateView.Project(presenter).Generation == GenerationState::Running;
                const bool cAccepted = presenter.Generate().HasValue();
                asyncMetrics.supersededKeptRunningOnEdit =
                    (bEditKeptRunning && bAccepted && cEditKeptRunning && cAccepted) ? 1 : 0;

                smokeGate.ReleaseAll();
                int wrongActiveObserved = 0;
                bool sawNonPriorDuringRun = false;
                const auto supersedeDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
                while (stateView.Project(presenter).Generation == GenerationState::Running &&
                       std::chrono::steady_clock::now() < supersedeDeadline)
                {
                    window->PumpMessages();
                    if (!frameOnce(false))
                    {
                        return 1;
                    }
                    ++asyncMetrics.framesWhileNewestRunning;
                    const std::shared_ptr<const Catalog> activeNow = stateView.Project(presenter).ActiveCatalog;
                    if (activeNow == nullptr ||
                        activeNow->Metadata().GenerationSeed == supersededSeedA ||
                        activeNow->Metadata().GenerationSeed == displacedSeedB)
                    {
                        ++wrongActiveObserved;
                    }
                    else if (activeNow != priorSkyBeforeAsync)
                    {
                        sawNonPriorDuringRun = true;
                    }
                }
                asyncMetrics.displacedAndStalePublishedCount = wrongActiveObserved;
                (void)sawNonPriorDuringRun;

                const GeneratorViewState afterNewestView = stateView.Project(presenter);
                asyncMetrics.newestCanonicalParity =
                    (directC.HasValue() && afterNewestView.ActiveCatalog != nullptr &&
                     afterNewestView.ActiveCatalog != priorSkyBeforeAsync &&
                     afterNewestView.ActiveCatalog->Stars() == directC.Value().Stars() &&
                     afterNewestView.ActiveCatalog->Metadata() == directC.Value().Metadata() &&
                     afterNewestView.Recipe.Settings.Seed == recipeC.Settings.Seed &&
                     afterNewestView.ActiveCatalog->Metadata().GenerationSeed == recipeC.Settings.Seed) ? 1 : 0;
                asyncMetrics.newestGenerationIdleAndCompleteStatus =
                    (afterNewestView.Generation == GenerationState::Idle &&
                     !afterNewestView.GenerationPending &&
                     !afterNewestView.LastError.has_value() &&
                     afterNewestView.StatusStringId == "status.generationComplete" &&
                     afterNewestView.GenerationProgress == 1.0 &&
                     !afterNewestView.CanCancel) ? 1 : 0;
                asyncMetrics.elapsedMsPositive =
                    (afterNewestView.LastGenerationElapsedMs > 0.0) ? 1 : 0;

                presenter.SetGenerationSettings(savedAsyncGenSettings);
                presenter.LoadCatalog(realSkyPath);
                presenter.SetRotation(savedAsyncRotation);
                presenter.SetApplicationSettings(savedAsyncAppSettings);
                presenter.DismissError();
                if (!frameOnce(false))
                {
                    return 1;
                }
                const GeneratorViewState restoredAfterAsync = stateView.Project(presenter);
                asyncMetrics.realSkyRestoredAfterAsync =
                    (restoredAfterAsync.ActiveCatalog != nullptr &&
                     restoredAfterAsync.ActiveStarCount == 109400U &&
                     NormalizedComparePath(restoredAfterAsync.ActiveCatalogPath) == realSkyCompare &&
                     restoredAfterAsync.Generation == GenerationState::Idle &&
                     restoredAfterAsync.Rotation == savedAsyncRotation) ? 1 : 0;

                asyncSmokeOk = asyncSmokeOk &&
                    asyncMetrics.blockedFramesRendered >= 12 &&
                    asyncMetrics.blockedCatalogPreserved == 1 &&
                    asyncMetrics.editDuringRunKeptRunning == 1 &&
                    asyncMetrics.cancelQuiet == 1 &&
                    asyncMetrics.cancelLeftDraftPending == 1 &&
                    asyncMetrics.lateCancelPreservedCatalog == 1 &&
                    asyncMetrics.supersededKeptRunningOnEdit == 1 &&
                    asyncMetrics.displacedAndStalePublishedCount == 0 &&
                    asyncMetrics.newestCanonicalParity == 1 &&
                    asyncMetrics.newestGenerationIdleAndCompleteStatus == 1 &&
                    asyncMetrics.framesWhileNewestRunning >= 1 &&
                    asyncMetrics.elapsedMsPositive == 1 &&
                    asyncMetrics.realSkyRestoredAfterAsync == 1;
            }

            if (!asyncSmokeOk)
            {
                std::cerr << "TheStars Generator error (asyncSmokeChecks): async responsiveness/supersession self-check failed\n";
                return 1;
            }

            presenter.ShutdownGeneration();
            asyncMetrics.shutdownJoinedBeforePersist =
                (generationQueue.IsShutdown() && generationQueue.ActiveJobId() == 0 &&
                 smokeGate.ActiveWorkCalls.load(std::memory_order_acquire) == 0) ? 1 : 0;
            if (asyncMetrics.shutdownJoinedBeforePersist != 1)
            {
                std::cerr << "TheStars Generator error (asyncSmokeShutdown): executor not joined before persistence\n";
                return 1;
            }

            if (!savePersistenceOnExit(true))
            {
                return 1;
            }

            window->SetInputRouter(nullptr);
            renderer.reset();
            window->Shutdown();
            if (!window->IsShutdownClean())
            {
                std::cerr << "TheStars Generator error (smokeShutdown): window/class/D3D11/ImGui teardown not clean\n";
                return 1;
            }

            {
                const std::wstring metricsEnv = ReadEnvWide(L"THESTARS_SMOKE_METRICS_PATH");
                if (!metricsEnv.empty())
                {
                    std::ofstream m(std::filesystem::path(metricsEnv), std::ios::binary | std::ios::trunc);
                    m << "{\n"
                      << "  \"rotationFrameUploadsAdded\": " << reviewMetrics.rotationFrameUploadsAdded << ",\n"
                      << "  \"tempExportUploads\": " << reviewMetrics.tempExportUploads << ",\n"
                      << "  \"exportRestoreUploads\": " << reviewMetrics.exportRestoreUploads << ",\n"
                      << "  \"requestedMismatchBytes\": " << reviewMetrics.requestedMismatchBytes << ",\n"
                      << "  \"bakedMismatchBytes\": " << reviewMetrics.bakedMismatchBytes << ",\n"
                      << "  \"rendererRestoredBitExact\": " << reviewMetrics.rendererRestoredBitExact << ",\n"
                      << "  \"postExportFrameWithoutReupload\": " << reviewMetrics.postExportFrameWithoutReupload << ",\n"
                      << "  \"exportOverwriteConfirmRestored\": " << reviewMetrics.exportOverwriteConfirmRestored << ",\n"
                      << "  \"unsavedDialogCallsBeforeConfirm\": " << reviewMetrics.unsavedDialogCallsBeforeConfirm << ",\n"
                      << "  \"unsavedDialogCallsAfterConfirm\": " << reviewMetrics.unsavedDialogCallsAfterConfirm << ",\n"
                      << "  \"unsavedBytesUnchangedBeforeConfirm\": " << reviewMetrics.unsavedBytesUnchangedBeforeConfirm << ",\n"
                      << "  \"unsavedPendingKindCatalogPath\": " << reviewMetrics.unsavedPendingKindCatalogPath << ",\n"
                      << "  \"unsavedOverwrittenAfterConfirm\": " << reviewMetrics.unsavedOverwrittenAfterConfirm << ",\n"
                      << "  \"unsavedCancelPreservedPriorBytes\": " << reviewMetrics.unsavedCancelPreservedPriorBytes << ",\n"
                      << "  \"unsavedNativeDialogCancelClean\": " << reviewMetrics.unsavedNativeDialogCancelClean << ",\n"
                      << "  \"postChecksStateRestored\": " << reviewMetrics.postChecksStateRestored << ",\n"
                      << "  \"asyncBlockedFramesRendered\": " << asyncMetrics.blockedFramesRendered << ",\n"
                      << "  \"asyncBlockedCatalogPreserved\": " << asyncMetrics.blockedCatalogPreserved << ",\n"
                      << "  \"asyncEditDuringRunKeptRunning\": " << asyncMetrics.editDuringRunKeptRunning << ",\n"
                      << "  \"asyncCancelQuiet\": " << asyncMetrics.cancelQuiet << ",\n"
                      << "  \"asyncCancelLeftDraftPending\": " << asyncMetrics.cancelLeftDraftPending << ",\n"
                      << "  \"asyncLateCancelPreservedCatalog\": " << asyncMetrics.lateCancelPreservedCatalog << ",\n"
                      << "  \"asyncSupersededKeptRunningOnEdit\": " << asyncMetrics.supersededKeptRunningOnEdit << ",\n"
                      << "  \"asyncDisplacedAndStalePublishedCount\": " << asyncMetrics.displacedAndStalePublishedCount << ",\n"
                      << "  \"asyncNewestCanonicalParity\": " << asyncMetrics.newestCanonicalParity << ",\n"
                      << "  \"asyncNewestGenerationIdleAndCompleteStatus\": " << asyncMetrics.newestGenerationIdleAndCompleteStatus << ",\n"
                      << "  \"asyncFramesWhileNewestRunning\": " << asyncMetrics.framesWhileNewestRunning << ",\n"
                      << "  \"asyncElapsedMsPositive\": " << asyncMetrics.elapsedMsPositive << ",\n"
                      << "  \"asyncRealSkyRestoredAfterAsync\": " << asyncMetrics.realSkyRestoredAfterAsync << ",\n"
                      << "  \"asyncShutdownJoinedBeforePersist\": " << asyncMetrics.shutdownJoinedBeforePersist << "\n"
                      << "}\n";
                }
            }
            smokeVerified = true;
        }
    }

    if (smokeMode)
    {
        if (!smokeVerified)
        {
            return 1;
        }
        const HRESULT hrAfter = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (hrAfter != S_OK)
        {
            if (SUCCEEDED(hrAfter))
            {
                CoUninitialize();
            }
            std::cerr << "TheStars Generator error (smokeComBalance): thread COM count not zero after teardown [hr="
                      << static_cast<std::int64_t>(hrAfter) << "]\n";
            return 1;
        }
        CoUninitialize();
        std::cout << kSmokeSuccessLine << '\n';
        return 0;
    }
    return interactiveResult;
}
}
