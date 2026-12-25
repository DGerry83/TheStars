#include "Composition.h"
#include "Infrastructure/Generator/Win32Window.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/Result.h"
#include "TheStars/D3D11/D3D11Renderer.h"

#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

using namespace TheStars;

namespace
{
constexpr int kSmokeFrameCount = 5;
constexpr char kSmokeSuccessLine[] =
    "smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 blackVerified=1";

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

void PrintError(const char* context, const TheStars::Error& error)
{
    std::cerr << "TheStars Generator error (" << context << "): " << error.Message
              << " [code=" << static_cast<std::uint32_t>(error.Code) << ']';
    if (error.Field.has_value())
    {
        std::cerr << " [field=" << *error.Field << ']';
    }
    if (error.PlatformCode.has_value())
    {
        std::cerr << " [platformCode=" << *error.PlatformCode << ']';
    }
    std::cerr << '\n';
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

Result<TheStars::None> VerifyBackbufferBlack(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    IDXGISwapChain* swapChain,
    std::uint32_t expectedWidth,
    std::uint32_t expectedHeight)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> backBuffer;
    const HRESULT getBufferHr = swapChain->GetBuffer(
        0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(backBuffer.GetAddressOf()));
    if (FAILED(getBufferHr))
    {
        return Result<TheStars::None>::Failure(Error{
            TheStars::ErrorCode::ReadbackFailed,
            "Smoke backbuffer GetBuffer failed",
            std::nullopt,
            "backbuffer",
            std::nullopt,
            static_cast<std::int64_t>(getBufferHr)});
    }

    D3D11_TEXTURE2D_DESC desc{};
    backBuffer->GetDesc(&desc);
    if (desc.Width != expectedWidth || desc.Height != expectedHeight)
    {
        return Result<TheStars::None>::Failure(Error{
            TheStars::ErrorCode::ReadbackFailed,
            "Smoke backbuffer dimensions differ from expected client size",
            std::nullopt,
            "backbufferSize",
            std::nullopt,
            std::nullopt});
    }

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
        return Result<TheStars::None>::Failure(Error{
            TheStars::ErrorCode::ReadbackFailed,
            "Smoke staging texture creation failed",
            std::nullopt,
            "staging",
            std::nullopt,
            static_cast<std::int64_t>(createHr)});
    }

    context->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, backBuffer.Get(), 0, nullptr);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT mapHr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(mapHr))
    {
        return Result<TheStars::None>::Failure(Error{
            TheStars::ErrorCode::ReadbackFailed,
            "Smoke staging Map failed",
            std::nullopt,
            "map",
            std::nullopt,
            static_cast<std::int64_t>(mapHr)});
    }

    std::uint64_t nonBlackPixels = 0;
    for (std::uint32_t y = 0; y < expectedHeight; ++y)
    {
        const auto* row = static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch;
        for (std::uint32_t x = 0; x < expectedWidth; ++x)
        {
            const std::uint8_t* pixel = row + static_cast<std::size_t>(x) * 4U;
            if (pixel[0] != 0U || pixel[1] != 0U || pixel[2] != 0U || pixel[3] != 255U)
            {
                ++nonBlackPixels;
            }
        }
    }
    context->Unmap(staging.Get(), 0);

    if (nonBlackPixels != 0)
    {
        return Result<TheStars::None>::Failure(Error{
            TheStars::ErrorCode::ReadbackFailed,
            "Smoke viewport not black: nonBlackPixels=" + std::to_string(nonBlackPixels),
            std::nullopt,
            "viewportBlack",
            std::nullopt,
            std::nullopt});
    }
    return Result<TheStars::None>::Success();
}

bool VerifyInitialWindowProperties(const TheStars::Win32Window& window, std::string& failureReason)
{
    HWND hwnd = window.Hwnd();
    RECT rect{};
    if (GetClientRect(hwnd, &rect) == FALSE)
    {
        failureReason = "GetClientRect failed";
        return false;
    }
    if (rect.right - rect.left != static_cast<LONG>(TheStars::Win32Window::DefaultClientWidth) ||
        rect.bottom - rect.top != static_cast<LONG>(TheStars::Win32Window::DefaultClientHeight))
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
}

namespace TheStars
{
AppConfig Composition::CreateConfig() const
{
    return AppConfig{TheStars::ProductName, TheStars::Version};
}

int Composition::RunGenerator(bool smokeMode) const
{
    bool smokeVerified = false;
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

        auto rendererResult = D3D11Renderer::Create(window->Device(), window->ImmediateContext());
        if (!rendererResult.HasValue())
        {
            PrintError("renderer.Create", rendererResult.Error());
            return 1;
        }
        auto renderer = std::move(rendererResult).Value();

        const Camera camera{};
        const RenderSettings settings{};
        std::uint32_t allocatedWidth = 0;
        std::uint32_t allocatedHeight = 0;

        auto renderOneFrame = [&](bool vsync) -> bool
        {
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
            const auto renderResult = renderer->Render(camera, settings, target);
            if (!renderResult.HasValue())
            {
                PrintError("renderer.Render", renderResult.Error());
                return false;
            }
            const auto endResult = window->EndFrame(vsync);
            if (!endResult.HasValue())
            {
                PrintError("window.EndFrame", endResult.Error());
                return false;
            }
            return true;
        };

        if (!smokeMode)
        {
            while (window->PumpMessages())
            {
                if (!renderOneFrame(true))
                {
                    return 1;
                }
            }
            return 0;
        }

        std::string failureReason;
        if (!VerifyInitialWindowProperties(*window, failureReason))
        {
            std::cerr << "TheStars Generator error (smokeInitial): " << failureReason << '\n';
            return 1;
        }

        int framesRendered = 0;
        if (!renderOneFrame(false))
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

        if (!renderOneFrame(false))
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

        if (!renderOneFrame(false))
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

        if (!renderOneFrame(false))
        {
            return 1;
        }
        ++framesRendered;
        const std::uint32_t deviceRefsAfterFrame4 = QueryComRefCount(window->Device());
        const std::uint32_t contextRefsAfterFrame4 = QueryComRefCount(window->ImmediateContext());

        if (!renderOneFrame(false))
        {
            return 1;
        }
        ++framesRendered;
        const std::uint32_t deviceRefsAfterFrame5 = QueryComRefCount(window->Device());
        const std::uint32_t contextRefsAfterFrame5 = QueryComRefCount(window->ImmediateContext());

        if (framesRendered != kSmokeFrameCount ||
            window->ClientWidth() != Win32Window::DefaultClientWidth ||
            window->ClientHeight() != Win32Window::DefaultClientHeight ||
            window->Target().Width != Win32Window::DefaultClientWidth ||
            window->Target().Height != Win32Window::DefaultClientHeight)
        {
            std::cerr << "TheStars Generator error (smokeFinalGeometry): frames=" << framesRendered << '\n';
            return 1;
        }
        if (deviceRefsAfterFrame4 != deviceRefsAfterFrame5 ||
            contextRefsAfterFrame4 != contextRefsAfterFrame5)
        {
            std::cerr << "TheStars Generator error (smokeComRefs): device ref delta "
                      << deviceRefsAfterFrame5 << " vs " << deviceRefsAfterFrame4 << " or context ref delta "
                      << contextRefsAfterFrame5 << " vs " << contextRefsAfterFrame4 << '\n';
            return 1;
        }

        const auto blackCheck = VerifyBackbufferBlack(
            window->Device(),
            window->ImmediateContext(),
            window->SwapChain(),
            Win32Window::DefaultClientWidth,
            Win32Window::DefaultClientHeight);
        if (!blackCheck.HasValue())
        {
            PrintError("smokeBlackViewport", blackCheck.Error());
            return 1;
        }

        renderer.reset();
        window->Shutdown();
        if (!window->IsShutdownClean())
        {
            std::cerr << "TheStars Generator error (smokeShutdown): window/class/D3D11/ImGui teardown not clean\n";
            return 1;
        }
        smokeVerified = true;
    }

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
}
