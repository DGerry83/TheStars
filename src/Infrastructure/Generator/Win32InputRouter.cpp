#include "Win32InputRouter.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace TheStars
{
namespace
{
constexpr std::intptr_t kConsumed = 1;
constexpr std::intptr_t kNotConsumed = 0;
constexpr std::intptr_t kRepeatFlagMask = 0x40000000LL;
constexpr float kFullCircleDegrees = 360.0F;
constexpr float kHalfCircleDegrees = 180.0F;
constexpr float kWheelNotchDelta = 120.0F;

float WrapYawDegrees(float yaw) noexcept
{
    float wrapped = std::fmod(yaw + kHalfCircleDegrees, kFullCircleDegrees);
    if (wrapped < 0.0F)
    {
        wrapped += kFullCircleDegrees;
    }
    return wrapped - kHalfCircleDegrees;
}

bool IsCtrlVirtualKey(std::uintptr_t key) noexcept
{
    return key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL;
}
}

Win32InputRouter::Win32InputRouter(HWND hwnd, ImGuiContext* context) noexcept
    : Hwnd_(hwnd), Context_(context)
{
    RefreshDefaultBounds();
}

Win32InputRouter::~Win32InputRouter()
{
    Shutdown();
}

HWND Win32InputRouter::Hwnd() const noexcept
{
    return Hwnd_;
}

const ViewportCameraState& Win32InputRouter::CameraState() const noexcept
{
    return CameraState_;
}

void Win32InputRouter::SetCameraState(const ViewportCameraState& state) noexcept
{
    if (!state.IsFinite())
    {
        return;
    }
    CameraState_.YawDegrees = WrapYawDegrees(state.YawDegrees);
    CameraState_.PitchDegrees = std::clamp(state.PitchDegrees, kMinPitchDegrees, kMaxPitchDegrees);
    CameraState_.VerticalFovDegrees = std::clamp(
        state.VerticalFovDegrees, kMinVerticalFovDegrees, kMaxVerticalFovDegrees);
}

void Win32InputRouter::ResetCamera() noexcept
{
    CameraState_ = ViewportCameraState{};
}

bool Win32InputRouter::UiVisible() const noexcept
{
    return UiVisible_;
}

void Win32InputRouter::SetUiVisible(bool visible) noexcept
{
    UiVisible_ = visible;
}

bool Win32InputRouter::IsMouseCaptured() const noexcept
{
    return RmbCaptured_;
}

Win32InputRouter::ViewportBounds Win32InputRouter::Bounds() const noexcept
{
    return Bounds_;
}

void Win32InputRouter::SetViewportBounds(ViewportBounds bounds) noexcept
{
    UseFullClientBounds_ = false;
    Bounds_ = bounds;
}

void Win32InputRouter::ResetViewportBoundsToFullClient() noexcept
{
    UseFullClientBounds_ = true;
    RefreshDefaultBounds();
}

std::uint32_t Win32InputRouter::ConsumeActions() noexcept
{
    const std::uint32_t actions = PendingActions_;
    PendingActions_ = 0;
    return actions;
}

std::intptr_t Win32InputRouter::HandleWindowMessage(
    unsigned int msg,
    std::uintptr_t wParam,
    std::intptr_t lParam) noexcept
{
    return HandleMessage(msg, wParam, lParam, ReadCaptureState());
}

Win32InputRouter::InputCaptureState Win32InputRouter::ReadCaptureState() const noexcept
{
    InputCaptureState state{};
    if (Context_ != nullptr)
    {
        ImGuiContext* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(Context_);
        const ImGuiIO& io = ImGui::GetIO();
        state.WantCaptureMouse = io.WantCaptureMouse;
        state.WantCaptureKeyboard = io.WantCaptureKeyboard;
        state.WantTextInput = io.WantTextInput;
        ImGui::SetCurrentContext(previous);
    }
    return state;
}

std::intptr_t Win32InputRouter::HandleMessage(
    unsigned int msg,
    std::uintptr_t wParam,
    std::intptr_t lParam,
    const InputCaptureState& capture) noexcept
{
    switch (msg)
    {
    case WM_MOUSEMOVE:
    {
        if (!RmbCaptured_)
        {
            return kNotConsumed;
        }
        const std::int32_t x = static_cast<std::int16_t>(lParam & 0xFFFFLL);
        const std::int32_t y = static_cast<std::int16_t>((lParam >> 16) & 0xFFFFLL);
        if (HasMouseAnchor_)
        {
            ApplyLookDelta(x - LastMouseX_, y - LastMouseY_);
        }
        LastMouseX_ = x;
        LastMouseY_ = y;
        HasMouseAnchor_ = true;
        return kConsumed;
    }
    case WM_RBUTTONDOWN:
    {
        RefreshDefaultBounds();
        const std::int32_t x = static_cast<std::int16_t>(lParam & 0xFFFFLL);
        const std::int32_t y = static_cast<std::int16_t>((lParam >> 16) & 0xFFFFLL);
        if (!capture.WantCaptureMouse && !RmbCaptured_ && ContainsViewportPoint(x, y))
        {
            if (Hwnd_ != nullptr && IsWindow(Hwnd_) != FALSE)
            {
                SetCapture(Hwnd_);
            }
            RmbCaptured_ = true;
            LastMouseX_ = x;
            LastMouseY_ = y;
            HasMouseAnchor_ = true;
            return kConsumed;
        }
        return kNotConsumed;
    }
    case WM_RBUTTONUP:
    {
        if (!RmbCaptured_)
        {
            return kNotConsumed;
        }
        ReleaseOwnedCapture();
        return kConsumed;
    }
    case WM_MOUSEWHEEL:
    {
        RefreshDefaultBounds();
        const std::int32_t screenX = static_cast<std::int16_t>(lParam & 0xFFFFLL);
        const std::int32_t screenY = static_cast<std::int16_t>((lParam >> 16) & 0xFFFFLL);
        std::int32_t clientX = screenX;
        std::int32_t clientY = screenY;
        if (Hwnd_ != nullptr && IsWindow(Hwnd_) != FALSE)
        {
            POINT point{static_cast<LONG>(screenX), static_cast<LONG>(screenY)};
            if (ScreenToClient(Hwnd_, &point) != FALSE)
            {
                clientX = static_cast<std::int32_t>(point.x);
                clientY = static_cast<std::int32_t>(point.y);
            }
        }
        if (capture.WantCaptureMouse || !ContainsViewportPoint(clientX, clientY))
        {
            return kNotConsumed;
        }
        const std::int32_t delta = static_cast<std::int16_t>(
            static_cast<std::uint16_t>((wParam >> 16U) & 0xFFFFU));
        ApplyWheelDelta(delta);
        return kConsumed;
    }
    case WM_KEYDOWN:
    {
        if (IsCtrlVirtualKey(wParam))
        {
            CtrlDown_ = true;
            return kNotConsumed;
        }

        const bool isRepeat = (lParam & kRepeatFlagMask) != 0;
        if (wParam == VK_ESCAPE)
        {
            if (isRepeat)
            {
                return kNotConsumed;
            }
            bool released = false;
            if (RmbCaptured_)
            {
                ReleaseOwnedCapture();
                released = true;
            }
            if (Hwnd_ != nullptr && IsWindow(Hwnd_) != FALSE && GetCapture() == Hwnd_)
            {
                ReleaseCapture();
                released = true;
            }
            return released ? kConsumed : kNotConsumed;
        }
        if (isRepeat)
        {
            return kNotConsumed;
        }
        if (wParam == VK_F1)
        {
            UiVisible_ = !UiVisible_;
            return kConsumed;
        }
        const bool keyboardBlocked = capture.WantCaptureKeyboard || capture.WantTextInput;
        if (keyboardBlocked)
        {
            return kNotConsumed;
        }
        if (wParam == VK_HOME)
        {
            ResetCamera();
            return kConsumed;
        }
        if (CtrlDown_ && (wParam == 'O' || wParam == 'o'))
        {
            PendingActions_ |= kActionLoadCatalog;
            return kConsumed;
        }
        if (CtrlDown_ && (wParam == 'S' || wParam == 's'))
        {
            PendingActions_ |= kActionSaveCatalog;
            return kConsumed;
        }
        return kNotConsumed;
    }
    case WM_KEYUP:
    {
        if (IsCtrlVirtualKey(wParam))
        {
            CtrlDown_ = false;
        }
        return kNotConsumed;
    }
    case WM_KILLFOCUS:
        ClearInteractionState();
        return kNotConsumed;
    case WM_ACTIVATEAPP:
        if (wParam == FALSE)
        {
            ClearInteractionState();
        }
        return kNotConsumed;
    case WM_CAPTURECHANGED:
    {
        const HWND newCapture = reinterpret_cast<HWND>(lParam);
        if (newCapture != Hwnd_)
        {
            RmbCaptured_ = false;
            HasMouseAnchor_ = false;
            CtrlDown_ = false;
        }
        return kNotConsumed;
    }
    case WM_CLOSE:
    case WM_DESTROY:
        ClearInteractionState();
        return kNotConsumed;
    case WM_SIZE:
        if (UseFullClientBounds_)
        {
            if (Hwnd_ != nullptr && IsWindow(Hwnd_) != FALSE)
            {
                RefreshDefaultBounds();
            }
            else
            {
                Bounds_ = ViewportBounds{
                    0,
                    0,
                    static_cast<std::int32_t>(LOWORD(lParam)),
                    static_cast<std::int32_t>(HIWORD(lParam))};
            }
        }
        return kNotConsumed;
    default:
        return kNotConsumed;
    }
}

void Win32InputRouter::Shutdown() noexcept
{
    ClearInteractionState();
    PendingActions_ = 0;
    UiVisible_ = true;
}

bool Win32InputRouter::ContainsViewportPoint(std::int32_t x, std::int32_t y) const noexcept
{
    return x >= Bounds_.Left && x < Bounds_.Right && y >= Bounds_.Top && y < Bounds_.Bottom;
}

void Win32InputRouter::RefreshDefaultBounds() noexcept
{
    if (!UseFullClientBounds_)
    {
        return;
    }
    if (Hwnd_ != nullptr && IsWindow(Hwnd_) != FALSE)
    {
        RECT rect{};
        if (GetClientRect(Hwnd_, &rect) != FALSE)
        {
            Bounds_.Left = 0;
            Bounds_.Top = 0;
            Bounds_.Right = static_cast<std::int32_t>(rect.right - rect.left);
            Bounds_.Bottom = static_cast<std::int32_t>(rect.bottom - rect.top);
            return;
        }
    }
    Bounds_.Left = 0;
    Bounds_.Top = 0;
}

void Win32InputRouter::ApplyLookDelta(std::int32_t dx, std::int32_t dy) noexcept
{
    CameraState_.YawDegrees = WrapYawDegrees(
        CameraState_.YawDegrees + static_cast<float>(dx) * kLookDegreesPerPixel);
    CameraState_.PitchDegrees = std::clamp(
        CameraState_.PitchDegrees - static_cast<float>(dy) * kLookDegreesPerPixel,
        kMinPitchDegrees,
        kMaxPitchDegrees);
}

void Win32InputRouter::ApplyWheelDelta(std::int32_t wheelDelta) noexcept
{
    const float notches = static_cast<float>(wheelDelta) / kWheelNotchDelta;
    const float fov = CameraState_.VerticalFovDegrees;
    const float nextFov = (notches > 0.0F)
        ? fov * std::pow(kWheelFovScalePerNotch, notches)
        : (notches < 0.0F ? fov / std::pow(kWheelFovScalePerNotch, -notches) : fov);
    CameraState_.VerticalFovDegrees = std::clamp(nextFov, kMinVerticalFovDegrees, kMaxVerticalFovDegrees);
}

void Win32InputRouter::ReleaseOwnedCapture() noexcept
{
    if (RmbCaptured_)
    {
        RmbCaptured_ = false;
        ReleaseCapture();
    }
    HasMouseAnchor_ = false;
}

void Win32InputRouter::ClearInteractionState() noexcept
{
    ReleaseOwnedCapture();
    CtrlDown_ = false;
}
}
