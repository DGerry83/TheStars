#pragma once

#include "TheStars/Core/Camera.h"

#include <cstdint>

#ifndef _WINDOWS_
struct HWND__;
using HWND = HWND__*;
#endif
struct ImGuiContext;

namespace TheStars
{
class Win32InputRouter final
{
public:
    static constexpr float kLookDegreesPerPixel = 0.125F;
    static constexpr float kWheelFovDegreesPerNotch = 2.0F;
    static constexpr float kMinVerticalFovDegrees = 20.0F;
    static constexpr float kMaxVerticalFovDegrees = 100.0F;
    static constexpr float kMinPitchDegrees = -89.0F;
    static constexpr float kMaxPitchDegrees = 89.0F;

    static constexpr std::uint32_t kActionLoadCatalog = 1U;
    static constexpr std::uint32_t kActionSaveCatalog = 2U;

    struct ViewportBounds
    {
        std::int32_t Left = 0;
        std::int32_t Top = 0;
        std::int32_t Right = 0;
        std::int32_t Bottom = 0;

        bool operator==(const ViewportBounds&) const = default;
    };

    struct InputCaptureState
    {
        bool WantCaptureMouse = false;
        bool WantCaptureKeyboard = false;
        bool WantTextInput = false;
    };

    Win32InputRouter(HWND hwnd, ImGuiContext* context = nullptr) noexcept;
    ~Win32InputRouter();

    Win32InputRouter(const Win32InputRouter&) = delete;
    Win32InputRouter& operator=(const Win32InputRouter&) = delete;
    Win32InputRouter(Win32InputRouter&&) = delete;
    Win32InputRouter& operator=(Win32InputRouter&&) = delete;

    HWND Hwnd() const noexcept;
    const ViewportCameraState& CameraState() const noexcept;
    void SetCameraState(const ViewportCameraState& state) noexcept;
    void ResetCamera() noexcept;

    bool UiVisible() const noexcept;
    void SetUiVisible(bool visible) noexcept;
    bool IsMouseCaptured() const noexcept;

    ViewportBounds Bounds() const noexcept;
    void SetViewportBounds(ViewportBounds bounds) noexcept;
    void ResetViewportBoundsToFullClient() noexcept;

    std::uint32_t ConsumeActions() noexcept;

    std::intptr_t HandleWindowMessage(
        unsigned int msg,
        std::uintptr_t wParam,
        std::intptr_t lParam) noexcept;
    std::intptr_t HandleMessage(
        unsigned int msg,
        std::uintptr_t wParam,
        std::intptr_t lParam,
        const InputCaptureState& capture) noexcept;

    InputCaptureState ReadCaptureState() const noexcept;
    void Shutdown() noexcept;

private:
    bool ContainsViewportPoint(std::int32_t x, std::int32_t y) const noexcept;
    void RefreshDefaultBounds() noexcept;
    void ApplyLookDelta(std::int32_t dx, std::int32_t dy) noexcept;
    void ApplyWheelDelta(std::int32_t wheelDelta) noexcept;
    void ReleaseOwnedCapture() noexcept;
    void ClearInteractionState() noexcept;

    HWND Hwnd_ = nullptr;
    ImGuiContext* Context_ = nullptr;
    ViewportCameraState CameraState_{};
    ViewportBounds Bounds_{};
    bool UseFullClientBounds_ = true;
    bool UiVisible_ = true;
    bool RmbCaptured_ = false;
    bool CtrlDown_ = false;
    bool HasMouseAnchor_ = false;
    std::int32_t LastMouseX_ = 0;
    std::int32_t LastMouseY_ = 0;
    std::uint32_t PendingActions_ = 0;
};
}
