#include "Win32Window.h"
#include "Win32InputRouter.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandlerEx(
    HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, ImGuiIO& io);

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

using namespace TheStars;

namespace
{
using Microsoft::WRL::ComPtr;

constexpr wchar_t kWindowClassName[] = L"TheStarsGeneratorWindowClass";
constexpr wchar_t kWindowTitle[] = L"TheStars Generator";

Error ShellError(
    ErrorCode code,
    std::string message,
    std::optional<std::string> field = std::nullopt,
    std::optional<std::int64_t> platformCode = std::nullopt)
{
    return Error{code, std::move(message), std::nullopt, std::move(field), std::nullopt, platformCode};
}

bool IsDeviceLostHResult(HRESULT hr) noexcept
{
    return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG;
}

Error HResultShellError(HRESULT hr, const char* stage)
{
    const ErrorCode code = IsDeviceLostHResult(hr) ? ErrorCode::DeviceRemoved : ErrorCode::RenderInitializationFailed;
    return ShellError(
        code,
        std::string("Win32/D3D11 shell failure at stage: ") + stage,
        std::string("win32Shell"),
        static_cast<std::int64_t>(hr));
}

class ThreadDpiContextGuard final
{
public:
    ThreadDpiContextGuard() noexcept
    {
        Previous_ = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Active_ = Previous_ != nullptr;
    }

    ~ThreadDpiContextGuard() noexcept
    {
        if (Active_)
        {
            SetThreadDpiAwarenessContext(Previous_);
        }
    }

    ThreadDpiContextGuard(const ThreadDpiContextGuard&) = delete;
    ThreadDpiContextGuard& operator=(const ThreadDpiContextGuard&) = delete;

private:
    DPI_AWARENESS_CONTEXT Previous_ = nullptr;
    bool Active_ = false;
};

bool AdjustClientRect(HWND hwnd, LONG width, LONG height, RECT& outRect) noexcept
{
    outRect = RECT{0, 0, width, height};
    const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_EXSTYLE));
    const UINT dpi = GetDpiForWindow(hwnd);
    return AdjustWindowRectExForDpi(&outRect, style, FALSE, exStyle, dpi != 0U ? dpi : 96U) != FALSE;
}
}

struct Win32Window::Impl
{
    HWND Window = nullptr;
    HINSTANCE Instance = nullptr;
    bool ClassRegistered = false;
    bool UnregisteredOk = false;

    ComPtr<ID3D11Device> Device;
    ComPtr<ID3D11DeviceContext> ImmediateContext;
    ComPtr<IDXGISwapChain> SwapChain;
    ComPtr<ID3D11RenderTargetView> Rtv;

    ImGuiContext* GuiContext = nullptr;
    ImGuiContext* PreviousGuiContext = nullptr;
    ImGuiIO* Io = nullptr;
    Win32InputRouter* InputRouter = nullptr;
    bool Win32BackendInitialized = false;
    bool Dx11BackendInitialized = false;
    bool FrameInProgress = false;

    std::uint32_t ClientWidth = Win32Window::DefaultClientWidth;
    std::uint32_t ClientHeight = Win32Window::DefaultClientHeight;
    bool ResizePending = false;
    std::uint32_t PendingWidth = 0;
    std::uint32_t PendingHeight = 0;

    bool Closed = false;
    bool ShutdownDone = false;
    bool ShutdownClean = false;
    std::optional<Error> FrameError;

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == WM_NCCREATE)
        {
            auto* createParams = reinterpret_cast<LPCREATESTRUCTW>(lParam);
            auto* self = createParams != nullptr ? static_cast<Impl*>(createParams->lpCreateParams) : nullptr;
            if (self != nullptr)
            {
                self->Window = hwnd;
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self != nullptr && self->Win32BackendInitialized && self->Io != nullptr)
        {
            const LRESULT handled = ImGui_ImplWin32_WndProcHandlerEx(hwnd, msg, wParam, lParam, *self->Io);
            if (handled != 0)
            {
                return handled;
            }
        }

        if (self != nullptr && self->InputRouter != nullptr)
        {
            const std::intptr_t inputHandled = self->InputRouter->HandleWindowMessage(msg, wParam, lParam);
            if (inputHandled != 0)
            {
                return static_cast<LRESULT>(inputHandled);
            }
        }

        switch (msg)
        {
        case WM_GETMINMAXINFO:
        {
            if (self != nullptr)
            {
                auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
                RECT minRect{};
                if (info != nullptr && AdjustClientRect(
                        hwnd,
                        static_cast<LONG>(Win32Window::MinClientWidth),
                        static_cast<LONG>(Win32Window::MinClientHeight),
                        minRect))
                {
                    info->ptMinTrackSize.x = minRect.right - minRect.left;
                    info->ptMinTrackSize.y = minRect.bottom - minRect.top;
                }
            }
            return 0;
        }
        case WM_SIZE:
        {
            if (self != nullptr)
            {
                RECT clientRect{};
                if (GetClientRect(hwnd, &clientRect) != FALSE)
                {
                    const auto width = static_cast<std::uint32_t>(clientRect.right - clientRect.left);
                    const auto height = static_cast<std::uint32_t>(clientRect.bottom - clientRect.top);
                    self->ClientWidth = width;
                    self->ClientHeight = height;
                    if (wParam != SIZE_MINIMIZED && width > 0U && height > 0U)
                    {
                        self->PendingWidth = width;
                        self->PendingHeight = height;
                        self->ResizePending = true;
                    }
                }
            }
            return 0;
        }
        case WM_DPICHANGED:
        {
            if (self != nullptr && lParam != 0)
            {
                const auto* suggested = reinterpret_cast<const RECT*>(lParam);
                SetWindowPos(
                    hwnd,
                    nullptr,
                    suggested->left,
                    suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        }
        case WM_CLOSE:
        {
            if (self != nullptr)
            {
                self->Closed = true;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY:
        {
            if (self != nullptr)
            {
                self->Closed = true;
            }
            return 0;
        }
        case WM_NCDESTROY:
        {
            const LRESULT result = DefWindowProcW(hwnd, msg, wParam, lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            if (self != nullptr && self->Window == hwnd)
            {
                self->Window = nullptr;
            }
            return result;
        }
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
    }

    Result<None> ApplyPendingResize()
    {
        if (!ResizePending)
        {
            return Result<None>::Success();
        }

        const std::uint32_t width = PendingWidth;
        const std::uint32_t height = PendingHeight;
        ResizePending = false;
        if (width == 0U || height == 0U)
        {
            return Result<None>::Success();
        }

        if (ImmediateContext != nullptr)
        {
            ImmediateContext->OMSetRenderTargets(0, nullptr, nullptr);
            ImmediateContext->Flush();
        }
        Rtv.Reset();

        const HRESULT resizeHr = SwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(resizeHr))
        {
            FrameError = HResultShellError(resizeHr, "ResizeBuffers");
            return Result<None>::Failure(*FrameError);
        }

        ComPtr<ID3D11Texture2D> backBuffer;
        const HRESULT bufferHr = SwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(backBuffer.GetAddressOf()));
        if (FAILED(bufferHr))
        {
            FrameError = HResultShellError(bufferHr, "GetBuffer");
            return Result<None>::Failure(*FrameError);
        }

        const HRESULT rtvHr = Device->CreateRenderTargetView(backBuffer.Get(), nullptr, &Rtv);
        if (FAILED(rtvHr))
        {
            FrameError = HResultShellError(rtvHr, "CreateRenderTargetView");
            return Result<None>::Failure(*FrameError);
        }

        RECT clientRect{};
        if (GetClientRect(Window, &clientRect) != FALSE)
        {
            ClientWidth = static_cast<std::uint32_t>(clientRect.right - clientRect.left);
            ClientHeight = static_cast<std::uint32_t>(clientRect.bottom - clientRect.top);
        }
        else
        {
            ClientWidth = width;
            ClientHeight = height;
        }
        return Result<None>::Success();
    }
};

Win32Window::Win32Window(std::unique_ptr<Impl> impl) noexcept : Impl_(std::move(impl))
{
}

Win32Window::~Win32Window()
{
    Shutdown();
}

Result<std::unique_ptr<Win32Window>> Win32Window::Create()
{
    auto impl = std::make_unique<Impl>();
    auto window = std::unique_ptr<Win32Window>(new Win32Window(std::move(impl)));
    Impl& state = *window->Impl_;

    ThreadDpiContextGuard dpiGuard;

    state.Instance = GetModuleHandleW(nullptr);
    if (state.Instance == nullptr)
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "GetModuleHandleW failed", "instance", GetLastError()));
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Impl::WindowProc;
    wc.hInstance = state.Instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512U));
    wc.hbrBackground = nullptr;
    wc.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512U));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = kWindowClassName;

    const ATOM atom = RegisterClassExW(&wc);
    if (atom == 0)
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "RegisterClassExW failed", "windowClass", GetLastError()));
    }
    state.ClassRegistered = true;

    RECT clientRect{0, 0, static_cast<LONG>(DefaultClientWidth), static_cast<LONG>(DefaultClientHeight)};
    const UINT initialDpi = GetDpiForSystem();
    AdjustWindowRectExForDpi(&clientRect, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW, initialDpi != 0U ? initialDpi : 96U);
    const int outerWidth = clientRect.right - clientRect.left;
    const int outerHeight = clientRect.bottom - clientRect.top;

    RECT workArea{};
    int posX = CW_USEDEFAULT;
    int posY = CW_USEDEFAULT;
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0) != FALSE)
    {
        posX = workArea.left + std::max(0L, (workArea.right - workArea.left - outerWidth) / 2);
        posY = workArea.top + std::max(0L, (workArea.bottom - workArea.top - outerHeight) / 2);
    }

    state.Window = CreateWindowExW(
        WS_EX_APPWINDOW,
        kWindowClassName,
        kWindowTitle,
        WS_OVERLAPPEDWINDOW,
        posX,
        posY,
        outerWidth,
        outerHeight,
        nullptr,
        nullptr,
        state.Instance,
        &state);
    if (state.Window == nullptr)
    {
        state.Window = nullptr;
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "CreateWindowExW failed", "hwnd", GetLastError()));
    }

    RECT exactOuter{};
    if (AdjustClientRect(state.Window, static_cast<LONG>(DefaultClientWidth), static_cast<LONG>(DefaultClientHeight), exactOuter))
    {
        SetWindowPos(
            state.Window,
            nullptr,
            0,
            0,
            exactOuter.right - exactOuter.left,
            exactOuter.bottom - exactOuter.top,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    RECT initialClient{};
    if (GetClientRect(state.Window, &initialClient) != FALSE)
    {
        state.ClientWidth = static_cast<std::uint32_t>(initialClient.right - initialClient.left);
        state.ClientHeight = static_cast<std::uint32_t>(initialClient.bottom - initialClient.top);
    }
    if (state.ClientWidth != DefaultClientWidth || state.ClientHeight != DefaultClientHeight)
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "Initial client size does not match 1600x900", "clientSize"));
    }

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferDesc.Width = state.ClientWidth;
    sd.BufferDesc.Height = state.ClientHeight;
    sd.BufferDesc.RefreshRate.Numerator = 0;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.OutputWindow = state.Window;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Flags = 0;

    const UINT deviceFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    const D3D_DRIVER_TYPE driverTypes[] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};
    HRESULT deviceHr = E_FAIL;
    bool deviceCreated = false;
    for (const D3D_DRIVER_TYPE driverType : driverTypes)
    {
        deviceHr = D3D11CreateDeviceAndSwapChain(
            nullptr,
            driverType,
            nullptr,
            deviceFlags,
            nullptr,
            0,
            D3D11_SDK_VERSION,
            &sd,
            &state.SwapChain,
            &state.Device,
            nullptr,
            &state.ImmediateContext);
        if (SUCCEEDED(deviceHr))
        {
            deviceCreated = true;
            break;
        }
        state.SwapChain.Reset();
        state.Device.Reset();
        state.ImmediateContext.Reset();
    }
    if (!deviceCreated)
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            HResultShellError(deviceHr, "D3D11CreateDeviceAndSwapChain"));
    }

    {
        ComPtr<ID3D11Texture2D> backBuffer;
        const HRESULT bufferHr = state.SwapChain->GetBuffer(
            0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(backBuffer.GetAddressOf()));
        if (FAILED(bufferHr))
        {
            return Result<std::unique_ptr<Win32Window>>::Failure(HResultShellError(bufferHr, "GetBuffer"));
        }
        const HRESULT rtvHr = state.Device->CreateRenderTargetView(backBuffer.Get(), nullptr, &state.Rtv);
        if (FAILED(rtvHr))
        {
            return Result<std::unique_ptr<Win32Window>>::Failure(HResultShellError(rtvHr, "CreateRenderTargetView"));
        }
    }

    state.PreviousGuiContext = ImGui::GetCurrentContext();
    state.GuiContext = ImGui::CreateContext();
    if (state.GuiContext == nullptr)
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "ImGui::CreateContext failed", "imguiContext"));
    }
    ImGui::SetCurrentContext(state.GuiContext);
    state.Io = &ImGui::GetIO();
    state.Io->IniFilename = nullptr;
    state.Io->LogFilename = nullptr;

    if (!ImGui_ImplWin32_Init(state.Window))
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "ImGui_ImplWin32_Init failed", "imguiWin32"));
    }
    state.Win32BackendInitialized = true;

    if (!ImGui_ImplDX11_Init(state.Device.Get(), state.ImmediateContext.Get()))
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "ImGui_ImplDX11_Init failed", "imguiDx11"));
    }
    state.Dx11BackendInitialized = true;

    if (!ImGui_ImplDX11_CreateDeviceObjects())
    {
        return Result<std::unique_ptr<Win32Window>>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "ImGui_ImplDX11_CreateDeviceObjects failed", "imguiDx11Objects"));
    }

    ShowWindow(state.Window, SW_SHOW);
    UpdateWindow(state.Window);
    window->PumpMessages();

    state.ResizePending = false;
    RECT shownClient{};
    if (GetClientRect(state.Window, &shownClient) != FALSE)
    {
        state.ClientWidth = static_cast<std::uint32_t>(shownClient.right - shownClient.left);
        state.ClientHeight = static_cast<std::uint32_t>(shownClient.bottom - shownClient.top);
    }

    return Result<std::unique_ptr<Win32Window>>::Success(std::move(window));
}

HWND Win32Window::Hwnd() const noexcept
{
    return Impl_->Window;
}

IDXGISwapChain* Win32Window::SwapChain() const noexcept
{
    return Impl_->SwapChain.Get();
}

ID3D11Device* Win32Window::Device() const noexcept
{
    return Impl_->Device.Get();
}

ID3D11DeviceContext* Win32Window::ImmediateContext() const noexcept
{
    return Impl_->ImmediateContext.Get();
}

RenderTarget Win32Window::Target() const noexcept
{
    return RenderTarget{Impl_->Rtv.Get(), Impl_->ClientWidth, Impl_->ClientHeight};
}

ImGuiContext* Win32Window::Context() const noexcept
{
    return Impl_->GuiContext;
}

std::uint32_t Win32Window::ClientWidth() const noexcept
{
    return Impl_->ClientWidth;
}

std::uint32_t Win32Window::ClientHeight() const noexcept
{
    return Impl_->ClientHeight;
}

float Win32Window::DpiScale() const noexcept
{
    if (Impl_->Window == nullptr)
    {
        return 1.0F;
    }
    return static_cast<float>(GetDpiForWindow(Impl_->Window)) / 96.0F;
}

void Win32Window::SetInputRouter(Win32InputRouter* router) noexcept
{
    if (Impl_ != nullptr)
    {
        Impl_->InputRouter = router;
    }
}

bool Win32Window::PumpMessages() noexcept
{
    if (Impl_ == nullptr || Impl_->Closed || Impl_->ShutdownDone)
    {
        return false;
    }

    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return !Impl_->Closed && Impl_->Window != nullptr;
}

void Win32Window::BeginFrame()
{
    if (Impl_->FrameInProgress)
    {
        return;
    }
    if (Impl_->Closed || Impl_->ShutdownDone || Impl_->Rtv == nullptr || Impl_->ImmediateContext == nullptr)
    {
        if (!Impl_->FrameError.has_value())
        {
            Impl_->FrameError = ShellError(ErrorCode::RenderInitializationFailed, "BeginFrame called on unavailable window", "window");
        }
        return;
    }

    bool frameTargetReady = true;
    if (const auto resizeResult = Impl_->ApplyPendingResize(); !resizeResult.HasValue())
    {
        Impl_->FrameError = resizeResult.Error();
        frameTargetReady = false;
    }

    ImGui::SetCurrentContext(Impl_->GuiContext);
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    Impl_->FrameInProgress = true;

    if (frameTargetReady && Impl_->Rtv != nullptr)
    {
        ID3D11RenderTargetView* rtvs[] = {Impl_->Rtv.Get()};
        Impl_->ImmediateContext->OMSetRenderTargets(1, rtvs, nullptr);
        const float clearColor[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        Impl_->ImmediateContext->ClearRenderTargetView(Impl_->Rtv.Get(), clearColor);

        const D3D11_VIEWPORT viewport{
            0.0F,
            0.0F,
            static_cast<float>(Impl_->ClientWidth),
            static_cast<float>(Impl_->ClientHeight),
            0.0F,
            1.0F};
        Impl_->ImmediateContext->RSSetViewports(1, &viewport);
    }
}

Result<None> Win32Window::EndFrame(bool vsync)
{
    if (Impl_->FrameError.has_value())
    {
        const Error error = *Impl_->FrameError;
        Impl_->FrameError.reset();
        return Result<None>::Failure(error);
    }
    if (!Impl_->FrameInProgress)
    {
        return Result<None>::Failure(
            ShellError(ErrorCode::RenderInitializationFailed, "EndFrame called without an active frame", "frame"));
    }

    ImGui::SetCurrentContext(Impl_->GuiContext);
    ID3D11RenderTargetView* rtvs[] = {Impl_->Rtv.Get()};
    Impl_->ImmediateContext->OMSetRenderTargets(1, rtvs, nullptr);
    ImGui::Render();
    Impl_->FrameInProgress = false;
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    const HRESULT presentHr = Impl_->SwapChain->Present(vsync ? 1U : 0U, 0);
    if (FAILED(presentHr))
    {
        return Result<None>::Failure(HResultShellError(presentHr, "Present"));
    }
    return Result<None>::Success();
}

void Win32Window::Shutdown() noexcept
{
    if (Impl_->ShutdownDone)
    {
        return;
    }

    Impl_->InputRouter = nullptr;
    if (Impl_->Window != nullptr && GetCapture() == Impl_->Window)
    {
        ReleaseCapture();
    }

    if (Impl_->FrameInProgress && Impl_->GuiContext != nullptr)
    {
        ImGui::SetCurrentContext(Impl_->GuiContext);
        ImGui::EndFrame();
        Impl_->FrameInProgress = false;
    }
    Impl_->FrameError.reset();

    if (Impl_->Dx11BackendInitialized)
    {
        ImGui::SetCurrentContext(Impl_->GuiContext);
        ImGui_ImplDX11_Shutdown();
        Impl_->Dx11BackendInitialized = false;
    }
    if (Impl_->Win32BackendInitialized)
    {
        ImGui::SetCurrentContext(Impl_->GuiContext);
        ImGui_ImplWin32_Shutdown();
        Impl_->Win32BackendInitialized = false;
    }
    if (Impl_->GuiContext != nullptr)
    {
        ImGui::SetCurrentContext(Impl_->GuiContext);
        ImGui::DestroyContext(Impl_->GuiContext);
        Impl_->GuiContext = nullptr;
    }
    ImGui::SetCurrentContext(Impl_->PreviousGuiContext);
    Impl_->PreviousGuiContext = nullptr;
    Impl_->Io = nullptr;

    Impl_->Rtv.Reset();
    Impl_->SwapChain.Reset();
    if (Impl_->ImmediateContext != nullptr)
    {
        Impl_->ImmediateContext->Flush();
    }
    Impl_->ImmediateContext.Reset();
    Impl_->Device.Reset();

    if (Impl_->Window != nullptr)
    {
        DestroyWindow(Impl_->Window);
        Impl_->Window = nullptr;
    }

    Impl_->UnregisteredOk = true;
    if (Impl_->ClassRegistered)
    {
        if (UnregisterClassW(kWindowClassName, Impl_->Instance) != FALSE)
        {
            Impl_->ClassRegistered = false;
        }
        else
        {
            Impl_->UnregisteredOk = false;
        }
    }

    Impl_->ShutdownClean =
        Impl_->UnregisteredOk &&
        !Impl_->ClassRegistered &&
        Impl_->Window == nullptr &&
        Impl_->Rtv == nullptr &&
        Impl_->SwapChain == nullptr &&
        Impl_->ImmediateContext == nullptr &&
        Impl_->Device == nullptr &&
        Impl_->GuiContext == nullptr &&
        !Impl_->Win32BackendInitialized &&
        !Impl_->Dx11BackendInitialized;
    Impl_->ShutdownDone = true;
}

bool Win32Window::IsShutdownClean() const noexcept
{
    return Impl_->ShutdownDone && Impl_->ShutdownClean;
}
