#pragma once

#include "TheStars/Core/Result.h"
#include "TheStars/D3D11/RenderTarget.h"

#include <cstdint>
#include <memory>

#ifndef _WINDOWS_
struct HWND__;
using HWND = HWND__*;
#endif
struct ID3D11Device;
struct ID3D11DeviceContext;
struct IDXGISwapChain;
struct ImGuiContext;

namespace TheStars
{
class Win32InputRouter;

class Win32Window final
{
public:
    static constexpr std::uint32_t DefaultClientWidth = 1600U;
    static constexpr std::uint32_t DefaultClientHeight = 900U;
    static constexpr std::uint32_t MinClientWidth = 1024U;
    static constexpr std::uint32_t MinClientHeight = 640U;

    static Result<std::unique_ptr<Win32Window>> Create();
    ~Win32Window();

    Win32Window(const Win32Window&) = delete;
    Win32Window& operator=(const Win32Window&) = delete;
    Win32Window(Win32Window&&) = delete;
    Win32Window& operator=(Win32Window&&) = delete;

    HWND Hwnd() const noexcept;
    IDXGISwapChain* SwapChain() const noexcept;
    ID3D11Device* Device() const noexcept;
    ID3D11DeviceContext* ImmediateContext() const noexcept;
    RenderTarget Target() const noexcept;
    ImGuiContext* Context() const noexcept;
    std::uint32_t ClientWidth() const noexcept;
    std::uint32_t ClientHeight() const noexcept;
    float DpiScale() const noexcept;

    void SetInputRouter(Win32InputRouter* router) noexcept;
    bool PumpMessages() noexcept;
    void BeginFrame();
    Result<None> EndFrame(bool vsync);
    void Shutdown() noexcept;
    bool IsShutdownClean() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> Impl_;

    explicit Win32Window(std::unique_ptr<Impl> impl) noexcept;
};
}
