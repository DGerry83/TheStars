#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "Infrastructure/Generator/Win32InputRouter.h"

#include <imgui.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <string>

using namespace TheStars;

namespace
{
int Checks = 0;
int Failures = 0;
bool CountAllocations = false;
std::size_t AllocationsDuringCount = 0;

void* AllocateChecked(std::size_t size)
{
    void* ptr = std::malloc(size == 0U ? 1U : size);
    if (ptr == nullptr)
    {
        throw std::bad_alloc();
    }
    return ptr;
}
}

void* operator new(std::size_t size)
{
    if (CountAllocations)
    {
        ++AllocationsDuringCount;
    }
    return AllocateChecked(size);
}

void* operator new[](std::size_t size)
{
    if (CountAllocations)
    {
        ++AllocationsDuringCount;
    }
    return AllocateChecked(size);
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

namespace
{
using InputCaptureState = Win32InputRouter::InputCaptureState;
using ViewportBounds = Win32InputRouter::ViewportBounds;

const InputCaptureState kNoCapture{};
constexpr std::intptr_t kRepeatFlag = 0x40000000LL;

std::intptr_t MakePointLParam(std::int32_t x, std::int32_t y) noexcept
{
    const auto low = static_cast<std::uint32_t>(static_cast<std::uint16_t>(x));
    const auto high = static_cast<std::uint32_t>(static_cast<std::uint16_t>(y));
    return static_cast<std::intptr_t>(low | (high << 16U));
}

bool Near(float a, float b, float tolerance = 1e-4F) noexcept
{
    return std::fabs(a - b) <= tolerance;
}

void Check(bool condition, const std::string& label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

class TestWindow final
{
public:
    TestWindow() noexcept
    {
        Instance_ = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &TestWindow::WndProc;
        wc.hInstance = Instance_;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512U));
        wc.lpszClassName = kClassName;
        ClassAtom_ = RegisterClassExW(&wc);

        RECT rect{0, 0, 800, 600};
        AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
        Window_ = CreateWindowExW(
            0,
            kClassName,
            L"Win32InputTests",
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            rect.right - rect.left,
            rect.bottom - rect.top,
            nullptr,
            nullptr,
            Instance_,
            nullptr);
    }

    ~TestWindow()
    {
        if (Window_ != nullptr)
        {
            DestroyWindow(Window_);
        }
        if (ClassAtom_ != 0)
        {
            UnregisterClassW(kClassName, Instance_);
        }
    }

    TestWindow(const TestWindow&) = delete;
    TestWindow& operator=(const TestWindow&) = delete;

    bool IsValid() const noexcept { return Window_ != nullptr && ClassAtom_ != 0; }
    HWND Handle() const noexcept { return Window_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == WM_NCCREATE)
        {
            auto* params = reinterpret_cast<LPCREATESTRUCTW>(lParam);
            auto* router = params != nullptr ? static_cast<Win32InputRouter*>(params->lpCreateParams) : nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(router));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        auto* router = reinterpret_cast<Win32InputRouter*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (router != nullptr)
        {
            const std::intptr_t handled = router->HandleMessage(
                msg, static_cast<std::uintptr_t>(wParam), static_cast<std::intptr_t>(lParam), kNoCapture);
            if (handled != 0 && msg != WM_CLOSE && msg != WM_DESTROY && msg != WM_KILLFOCUS)
            {
                return static_cast<LRESULT>(handled);
            }
        }

        const LRESULT result = DefWindowProcW(hwnd, msg, wParam, lParam);
        if (msg == WM_NCDESTROY)
        {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        return result;
    }

    static constexpr wchar_t kClassName[] = L"TheStarsWin32InputRouterTestWindow";
    HINSTANCE Instance_ = nullptr;
    ATOM ClassAtom_ = 0;
    HWND Window_ = nullptr;
};

void TestPressDragRelease()
{
    Win32InputRouter router(nullptr);
    router.SetViewportBounds(ViewportBounds{0, 0, 1600, 900});

    const ViewportCameraState initial{};
    Check(router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(10, 10), kNoCapture) == 0,
          "hover move without press is not consumed");
    Check(router.CameraState() == initial, "hover move without press leaves camera unchanged");

    Check(router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 200), kNoCapture) == 1,
          "RMB down inside viewport consumed");
    Check(router.IsMouseCaptured(), "RMB down inside viewport captures router drag");
    Check(router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(108, 204), kNoCapture) == 1,
          "captured move consumed");
    Check(Near(router.CameraState().YawDegrees, 1.0F), "dx=+8 turns yaw +1.0 deg");
    Check(Near(router.CameraState().PitchDegrees, -0.5F), "dy=+4 tilts pitch -0.5 deg");

    Check(router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(116, 192), kNoCapture) == 1,
          "second captured move consumed");
    Check(Near(router.CameraState().YawDegrees, 2.0F) && Near(router.CameraState().PitchDegrees, 1.0F),
          "accumulated drag deltas apply yaw=2 pitch=1");
    Check(Near(router.CameraState().VerticalFovDegrees, 60.0F), "drag does not change FOV");
    Check(router.CameraState().ToCamera().IsOrthonormal(), "dragged camera basis remains orthonormal");

    Check(router.HandleMessage(WM_RBUTTONUP, 0, MakePointLParam(116, 192), kNoCapture) == 1,
          "RMB up releases owned capture");
    Check(!router.IsMouseCaptured(), "router not captured after RMB up");
    Check(router.HandleMessage(WM_MOUSEMOVE, 0, MakePointLParam(300, 300), kNoCapture) == 0,
          "move after release ignored");
    Check(Near(router.CameraState().YawDegrees, 2.0F), "camera frozen after release");

    router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(500, 500), kNoCapture);
    router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(508, 500), kNoCapture);
    Check(Near(router.CameraState().YawDegrees, 3.0F) && Near(router.CameraState().PitchDegrees, 1.0F),
          "new drag anchors at new press point without jump from old release");

    const Camera cam = router.CameraState().ToCamera();
    Check(Near(cam.VerticalFovRadians, 60.0F * 3.14159265358979323846F / 180.0F, 1e-5F),
          "ToCamera converts vertical FOV degrees to radians");
}

void TestBoundsAndResize()
{
    Win32InputRouter router(nullptr);
    router.SetViewportBounds(ViewportBounds{100, 50, 300, 200});

    struct PressCase
    {
        std::int32_t X;
        std::int32_t Y;
        bool Expected;
        const char* Label;
    };
    const PressCase cases[] = {
        {100, 50, true, "top-left inclusive corner"},
        {299, 199, true, "bottom-right interior pixel"},
        {300, 150, false, "right edge exclusive"},
        {150, 200, false, "bottom edge exclusive"},
        {99, 100, false, "left of viewport"},
        {150, 49, false, "above viewport"},
        {150, 150, true, "center of bounds"},
    };
    for (const auto& c : cases)
    {
        router.HandleMessage(WM_RBUTTONUP, 0, 0, kNoCapture);
        router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(c.X, c.Y), kNoCapture);
        Check(router.IsMouseCaptured() == c.Expected, c.Label);
        router.HandleMessage(WM_RBUTTONUP, 0, MakePointLParam(c.X, c.Y), kNoCapture);
    }

    const float fovBefore = router.CameraState().VerticalFovDegrees;
    Check(router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(150, 100), kNoCapture) == 1,
          "wheel inside bounds consumed");
    Check(Near(router.CameraState().VerticalFovDegrees, fovBefore * Win32InputRouter::kWheelFovScalePerNotch), "wheel inside bounds scales FOV by 0.95");
    Check(router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(50, 100), kNoCapture) == 0,
          "wheel outside left bounds ignored");
    Check(router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(300, 100), kNoCapture) == 0,
          "wheel on right exclusive edge ignored");
    Check(Near(router.CameraState().VerticalFovDegrees, fovBefore * Win32InputRouter::kWheelFovScalePerNotch), "outside wheel leaves FOV unchanged");

    router.SetViewportBounds(ViewportBounds{100, 50, 100, 200});
    router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100), kNoCapture);
    Check(!router.IsMouseCaptured(), "empty zero-width bounds reject RMB press");

    router.SetViewportBounds(ViewportBounds{300, 50, 100, 200});
    router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(200, 100), kNoCapture);
    Check(!router.IsMouseCaptured(), "inverted bounds reject RMB press");

    Win32InputRouter fullClientRouter(nullptr);
    Check(fullClientRouter.Bounds() == ViewportBounds{0, 0, 0, 0},
          "null-hwnd default full-client bounds start empty");
    fullClientRouter.HandleMessage(WM_SIZE, 0, MakePointLParam(640, 480), kNoCapture);
    Check(fullClientRouter.Bounds() == ViewportBounds{0, 0, 640, 480}, "WM_SIZE updates default full-client bounds");
    fullClientRouter.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(639, 479), kNoCapture);
    Check(fullClientRouter.IsMouseCaptured(), "full-client interior pixel accepted");
    fullClientRouter.HandleMessage(WM_RBUTTONUP, 0, MakePointLParam(639, 479), kNoCapture);
    fullClientRouter.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(640, 479), kNoCapture);
    Check(!fullClientRouter.IsMouseCaptured(), "full-client exclusive right edge rejected");
    fullClientRouter.SetViewportBounds(ViewportBounds{0, 0, 10, 10});
    fullClientRouter.HandleMessage(WM_SIZE, 0, MakePointLParam(320, 240), kNoCapture);
    Check(fullClientRouter.Bounds() == ViewportBounds{0, 0, 10, 10}, "explicit bounds not overwritten by WM_SIZE");
    fullClientRouter.ResetViewportBoundsToFullClient();
    fullClientRouter.HandleMessage(WM_SIZE, 0, MakePointLParam(320, 240), kNoCapture);
    Check(fullClientRouter.Bounds() == ViewportBounds{0, 0, 320, 240}, "reset restores default full-client bounds");
}

void TestCaptureGatingAndImGuiContext()
{
    Win32InputRouter router(nullptr);
    router.SetViewportBounds(ViewportBounds{0, 0, 1600, 900});
    const InputCaptureState mouseCapture{true, false, false};
    const InputCaptureState keyboardCapture{false, true, false};
    const InputCaptureState textInput{false, false, true};

    router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100), mouseCapture);
    Check(!router.IsMouseCaptured(), "WantCaptureMouse blocks RMB press");
    router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(200, 200), kNoCapture);
    Check(Near(router.CameraState().YawDegrees, 0.0F), "ignored press does not rotate on later move");
    router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(100, 100), mouseCapture);
    Check(Near(router.CameraState().VerticalFovDegrees, 60.0F), "WantCaptureMouse blocks wheel FOV");

    router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100), kNoCapture);
    router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(108, 96), mouseCapture);
    Check(Near(router.CameraState().YawDegrees, 1.0F) && Near(router.CameraState().PitchDegrees, 0.5F),
          "active captured drag continues when WantCaptureMouse flips mid-drag");
    router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(116, 96), mouseCapture);
    Check(Near(router.CameraState().YawDegrees, 2.0F), "captured drag continues outside viewport bounds");

    router.HandleMessage(WM_KEYDOWN, VK_ESCAPE, 0, textInput);
    Check(!router.IsMouseCaptured(), "Esc releases RMB capture even under text input capture");

    router.SetCameraState(ViewportCameraState{10.0F, 20.0F, 50.0F});
    router.HandleMessage(WM_KEYDOWN, VK_HOME, 0, keyboardCapture);
    Check(Near(router.CameraState().YawDegrees, 10.0F), "WantCaptureKeyboard blocks Home");
    router.HandleMessage(WM_KEYDOWN, VK_HOME, 0, textInput);
    Check(Near(router.CameraState().YawDegrees, 10.0F), "WantTextInput blocks Home");

    router.HandleMessage(WM_KEYDOWN, VK_CONTROL, 0, kNoCapture);
    router.HandleMessage(WM_KEYDOWN, 'O', 0, keyboardCapture);
    router.HandleMessage(WM_KEYDOWN, 'S', 0, textInput);
    Check(router.ConsumeActions() == 0U, "keyboard/text capture blocks Ctrl+O and Ctrl+S");

    const bool beforeF1 = router.UiVisible();
    router.HandleMessage(WM_KEYDOWN, VK_F1, 0, textInput);
    Check(router.UiVisible() == !beforeF1, "F1 toggles UI visibility even under text input capture");
    router.HandleMessage(WM_KEYDOWN, VK_F1, 0, kNoCapture);
    router.HandleMessage(WM_KEYUP, VK_CONTROL, 0, kNoCapture);

    ImGuiContext* previousContext = ImGui::GetCurrentContext();
    ImGuiContext* routerContext = ImGui::CreateContext();
    ImGuiContext* unrelatedContext = ImGui::CreateContext();
    ImGui::SetCurrentContext(routerContext);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().LogFilename = nullptr;
    ImGui::GetIO().WantCaptureMouse = true;
    ImGui::GetIO().WantCaptureKeyboard = true;
    ImGui::GetIO().WantTextInput = false;
    ImGui::SetCurrentContext(unrelatedContext);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().LogFilename = nullptr;

    Win32InputRouter contextRouter(nullptr, routerContext);
    contextRouter.SetViewportBounds(ViewportBounds{0, 0, 1600, 900});
    contextRouter.HandleWindowMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(50, 50));
    Check(!contextRouter.IsMouseCaptured(), "router reads WantCaptureMouse from its explicit ImGuiContext");
    contextRouter.HandleWindowMessage(WM_KEYDOWN, VK_HOME, 0);
    Check(Near(contextRouter.CameraState().YawDegrees, 0.0F), "router reads WantCaptureKeyboard from ImGuiContext");
    Check(ImGui::GetCurrentContext() == unrelatedContext,
          "ReadCaptureState restores caller ImGui current context");

    ImGui::SetCurrentContext(routerContext);
    ImGui::GetIO().WantCaptureMouse = false;
    ImGui::GetIO().WantCaptureKeyboard = false;
    contextRouter.HandleWindowMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(50, 50));
    Check(contextRouter.IsMouseCaptured(), "context router captures when ImGui does not want mouse");
    contextRouter.HandleWindowMessage(WM_KEYDOWN, VK_ESCAPE, 0);
    Check(!contextRouter.IsMouseCaptured(), "context router Esc releases capture");

    ImGui::DestroyContext(routerContext);
    ImGui::DestroyContext(unrelatedContext);
    ImGui::SetCurrentContext(previousContext);
}

void TestWheelClampsAndCameraLimits()
{
    Win32InputRouter router(nullptr);
    router.SetViewportBounds(ViewportBounds{0, 0, 1600, 900});

    router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-120)), MakePointLParam(10, 10), kNoCapture);
    Check(Near(router.CameraState().VerticalFovDegrees, 60.0F / 0.95F), "wheel down one notch divides FOV by 0.95");
    router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(10, 10), kNoCapture);
    Check(Near(router.CameraState().VerticalFovDegrees, 60.0F), "wheel up one notch multiplies FOV by 0.95 back to 60");

    router.SetCameraState(ViewportCameraState{0.0F, 0.0F, 60.0F});
    router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(10, 10), kNoCapture);
    Check(Near(router.CameraState().VerticalFovDegrees, 57.0F), "initial 60 FOV inward notch gives 57 FOV");

    for (int i = 0; i < 150; ++i)
    {
        router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(10, 10), kNoCapture);
    }
    Check(Near(router.CameraState().VerticalFovDegrees, 1.0F), "repeated wheel up clamps FOV at minimum 1");
    for (int i = 0; i < 5; ++i)
    {
        router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(10, 10), kNoCapture);
    }
    Check(Near(router.CameraState().VerticalFovDegrees, 1.0F), "FOV stays at minimum 1 under further wheel up");

    router.SetCameraState(ViewportCameraState{0.0F, 0.0F, 20.0F});
    router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-60)), MakePointLParam(10, 10), kNoCapture);
    Check(Near(router.CameraState().VerticalFovDegrees, 20.0F / std::sqrt(0.95F)), "fractional half-notch outward scales FOV by 1/sqrt(0.95)");

    for (int i = 0; i < 150; ++i)
    {
        router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-120)), MakePointLParam(10, 10), kNoCapture);
    }
    Check(Near(router.CameraState().VerticalFovDegrees, 100.0F), "repeated wheel down clamps FOV at maximum 100");
    router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-120)), MakePointLParam(10, 10), kNoCapture);
    Check(Near(router.CameraState().VerticalFovDegrees, 100.0F), "FOV stays at maximum 100 under further wheel down");

    router.SetCameraState(ViewportCameraState{190.0F, 120.0F, 0.5F});
    Check(Near(router.CameraState().YawDegrees, -170.0F), "yaw 190 wraps to -170");
    Check(Near(router.CameraState().PitchDegrees, 89.0F), "pitch 120 clamps to 89");
    Check(Near(router.CameraState().VerticalFovDegrees, 1.0F), "SetCameraState clamps FOV 0.5 to 1");
    router.SetCameraState(ViewportCameraState{0.0F, 0.0F, 5.0F});
    Check(Near(router.CameraState().VerticalFovDegrees, 5.0F), "SetCameraState keeps interior FOV 5 unchanged");
    router.SetCameraState(ViewportCameraState{-190.0F, -120.0F, 200.0F});
    Check(Near(router.CameraState().YawDegrees, 170.0F) && Near(router.CameraState().PitchDegrees, -89.0F) &&
          Near(router.CameraState().VerticalFovDegrees, 100.0F),
          "negative yaw/pitch wrap/clamp and upper FOV clamp");

    const ViewportCameraState valid = router.CameraState();
    router.SetCameraState(ViewportCameraState{
        std::numeric_limits<float>::quiet_NaN(), 0.0F, 50.0F});
    Check(router.CameraState() == valid, "non-finite SetCameraState rejected leaving previous valid state");

    router.ResetCamera();
    router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(0, 0), kNoCapture);
    router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(1440, -1000), kNoCapture);
    Check(Near(router.CameraState().PitchDegrees, 89.0F) && Near(router.CameraState().YawDegrees, -180.0F),
          "extreme positive drag delta clamps pitch to 89 and wraps yaw to -180");
    Check(router.CameraState().YawDegrees >= -180.0F && router.CameraState().YawDegrees < 180.0F,
          "wrapped yaw stays in [-180, 180)");
    router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(1440, 5000), kNoCapture);
    Check(Near(router.CameraState().PitchDegrees, -89.0F), "extreme negative drag delta clamps pitch to -89");
    Check(router.CameraState().ToCamera().IsOrthonormal(), "clamped extreme pitch camera basis remains orthonormal");
    router.HandleMessage(WM_RBUTTONUP, 0, MakePointLParam(1440, 5000), kNoCapture);

    router.ResetCamera();
    Check(router.CameraState() == ViewportCameraState{} && router.CameraState().ToCamera().IsOrthonormal(),
          "ResetCamera restores default ViewportCameraState");
}

void TestShortcutsAndActions()
{
    Win32InputRouter router(nullptr);
    router.SetViewportBounds(ViewportBounds{0, 0, 1600, 900});

    Check(router.UiVisible(), "UI visible by default");
    router.HandleMessage(WM_KEYDOWN, VK_F1, 0, kNoCapture);
    Check(!router.UiVisible(), "F1 hides UI");
    router.HandleMessage(WM_KEYDOWN, VK_F1, kRepeatFlag, kNoCapture);
    Check(!router.UiVisible(), "F1 auto-repeat does not toggle UI");

    router.SetCameraState(ViewportCameraState{15.0F, 10.0F, 70.0F});
    router.HandleMessage(WM_KEYDOWN, VK_HOME, kRepeatFlag, kNoCapture);
    Check(!Near(router.CameraState().YawDegrees, 0.0F), "Home auto-repeat ignored");
    router.HandleMessage(WM_KEYDOWN, VK_HOME, 0, kNoCapture);
    Check(router.CameraState() == ViewportCameraState{}, "non-repeat Home resets camera orientation and FOV");
    router.HandleMessage(WM_KEYUP, VK_HOME, 0, kNoCapture);

    router.HandleMessage(WM_KEYDOWN, 'O', 0, kNoCapture);
    router.HandleMessage(WM_KEYDOWN, 'S', 0, kNoCapture);
    Check(router.ConsumeActions() == 0U, "O/S without Ctrl emit no actions");

    router.HandleMessage(WM_KEYDOWN, VK_LCONTROL, 0, kNoCapture);
    router.HandleMessage(WM_KEYDOWN, 'O', 0, kNoCapture);
    Check(router.ConsumeActions() == Win32InputRouter::kActionLoadCatalog, "Ctrl+O emits load catalog action");
    Check(router.ConsumeActions() == 0U, "consuming actions clears pending load action");
    router.HandleMessage(WM_KEYDOWN, 'O', kRepeatFlag, kNoCapture);
    Check(router.ConsumeActions() == 0U, "Ctrl+O auto-repeat suppressed");

    router.HandleMessage(WM_KEYDOWN, 'S', 0, kNoCapture);
    Check(router.ConsumeActions() == Win32InputRouter::kActionSaveCatalog, "Ctrl+S emits save catalog action");

    router.HandleMessage(WM_KEYDOWN, 'O', 0, kNoCapture);
    router.HandleMessage(WM_KEYDOWN, 'S', 0, kNoCapture);
    Check(router.ConsumeActions() == (Win32InputRouter::kActionLoadCatalog | Win32InputRouter::kActionSaveCatalog),
          "combined pending actions accumulate bits until consumed");
    router.HandleMessage(WM_KEYUP, VK_LCONTROL, 0, kNoCapture);

    router.HandleMessage(WM_KEYDOWN, VK_RCONTROL, 0, kNoCapture);
    router.HandleMessage(WM_KEYDOWN, 'o', 0, kNoCapture);
    router.HandleMessage(WM_KEYUP, VK_RCONTROL, 0, kNoCapture);
    Check(router.ConsumeActions() == Win32InputRouter::kActionLoadCatalog, "right Ctrl and lowercase key tracked");

    router.HandleMessage(WM_KEYDOWN, VK_CONTROL, 0, kNoCapture);
    router.HandleMessage(WM_KILLFOCUS, 0, 0, kNoCapture);
    router.HandleMessage(WM_KEYDOWN, 'O', 0, kNoCapture);
    Check(router.ConsumeActions() == 0U, "focus loss clears tracked Ctrl state");
}

void TestRealWin32WindowCaptureAndFocus()
{
    TestWindow testWindow;
    Check(testWindow.IsValid(), "real Win32 test window and class created");
    if (!testWindow.IsValid())
    {
        return;
    }

    HWND hwnd = testWindow.Handle();
    HWND otherWindow = CreateWindowExW(
        0, L"Static", L"capture-steal-helper", WS_OVERLAPPEDWINDOW,
        0, 0, 200, 200, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(otherWindow != nullptr, "secondary HWND for external capture steal created");

    {
        Win32InputRouter router(hwnd, nullptr);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&router));
        router.SetViewportBounds(ViewportBounds{0, 0, 800, 600});

        SendMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100));
        Check(router.IsMouseCaptured() && GetCapture() == hwnd, "real RMB press calls Win32 SetCapture on generator HWND");
        SendMessageW(hwnd, WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(120, 90));
        Check(Near(router.CameraState().YawDegrees, 2.5F) && Near(router.CameraState().PitchDegrees, 1.25F),
              "real Win32 WM_MOUSEMOVE during capture updates yaw/pitch");

        SendMessageW(hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
        Check(!router.IsMouseCaptured() && GetCapture() != hwnd, "Esc releases real Win32 mouse capture");
        SendMessageW(hwnd, WM_RBUTTONUP, 0, MakePointLParam(120, 90));

        SendMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100));
        Check(router.IsMouseCaptured() && GetCapture() == hwnd, "second real RMB press captures");
        SendMessageW(hwnd, WM_KILLFOCUS, 0, 0);
        Check(!router.IsMouseCaptured() && GetCapture() != hwnd, "WM_KILLFOCUS releases real Win32 mouse capture");
        const float yawAfterBlur = router.CameraState().YawDegrees;
        SendMessageW(hwnd, WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(300, 300));
        Check(Near(router.CameraState().YawDegrees, yawAfterBlur), "post-blur move does not rotate camera");

        SendMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100));
        Check(router.IsMouseCaptured() && GetCapture() == hwnd, "RMB captures before external capture steal");
        if (otherWindow != nullptr)
        {
            SetCapture(otherWindow);
            Check(!router.IsMouseCaptured(), "external WM_CAPTURECHANGED clears router capture flag");
            Check(GetCapture() == otherWindow, "external capture HWND now holds Win32 capture");
            ReleaseCapture();
        }

        SendMessageW(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100));
        Check(router.IsMouseCaptured() && GetCapture() == hwnd, "capture active before router Shutdown");
        router.Shutdown();
        Check(!router.IsMouseCaptured() && GetCapture() != hwnd, "router Shutdown releases Win32 capture");

        {
            Win32InputRouter scopedRouter(hwnd, nullptr);
            scopedRouter.SetViewportBounds(ViewportBounds{0, 0, 800, 600});
            scopedRouter.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(50, 50), kNoCapture);
            Check(GetCapture() == hwnd, "scoped router acquired Win32 capture");
        }
        Check(GetCapture() != hwnd, "router destructor releases Win32 capture");

        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        ReleaseCapture();
    }

    if (otherWindow != nullptr)
    {
        DestroyWindow(otherWindow);
    }
}

void TestRepeatedInputZeroAllocation()
{
    Win32InputRouter router(nullptr);
    router.SetViewportBounds(ViewportBounds{0, 0, 1600, 900});

    auto runBatch = [&](int iterations)
    {
        for (int i = 0; i < iterations; ++i)
        {
            router.HandleMessage(WM_RBUTTONDOWN, MK_RBUTTON, MakePointLParam(100, 100), kNoCapture);
            for (int step = 0; step < 8; ++step)
            {
                router.HandleMessage(WM_MOUSEMOVE, MK_RBUTTON, MakePointLParam(100 + step, 100 - step), kNoCapture);
            }
            router.HandleMessage(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), MakePointLParam(120, 120), kNoCapture);
            router.HandleMessage(WM_RBUTTONUP, 0, MakePointLParam(108, 92), kNoCapture);
            router.HandleMessage(WM_KEYDOWN, VK_ESCAPE, 0, kNoCapture);
            router.HandleMessage(WM_KEYDOWN, VK_HOME, 0, kNoCapture);
            router.HandleMessage(WM_KEYDOWN, VK_F1, 0, kNoCapture);
            router.HandleMessage(WM_KEYDOWN, VK_CONTROL, 0, kNoCapture);
            router.HandleMessage(WM_KEYDOWN, 'O', 0, kNoCapture);
            router.HandleMessage(WM_KEYDOWN, 'S', 0, kNoCapture);
            (void)router.ConsumeActions();
            router.HandleMessage(WM_KEYUP, VK_CONTROL, 0, kNoCapture);
            const Camera camera = router.CameraState().ToCamera();
            if (!camera.IsFinite())
            {
                ++AllocationsDuringCount;
            }
        }
    };

    runBatch(2000);
    AllocationsDuringCount = 0;
    CountAllocations = true;
    runBatch(20000);
    CountAllocations = false;

    Check(AllocationsDuringCount == 0U, "20,000 repeated input dispatch batches perform zero heap allocations");
    Check(router.CameraState().IsFinite() &&
          router.CameraState().VerticalFovDegrees >= Win32InputRouter::kMinVerticalFovDegrees &&
          router.CameraState().VerticalFovDegrees <= Win32InputRouter::kMaxVerticalFovDegrees &&
          router.CameraState().PitchDegrees >= Win32InputRouter::kMinPitchDegrees &&
          router.CameraState().PitchDegrees <= Win32InputRouter::kMaxPitchDegrees,
          "post-stress camera state finite and within pitch/FOV bounds");
    Check(!router.IsMouseCaptured(), "post-stress router capture state released");
}
}

int main()
{
    TestPressDragRelease();
    TestBoundsAndResize();
    TestCaptureGatingAndImGuiContext();
    TestWheelClampsAndCameraLimits();
    TestShortcutsAndActions();
    TestRealWin32WindowCaptureAndFocus();
    TestRepeatedInputZeroAllocation();

    if (Failures != 0)
    {
        std::cerr << Failures << " Win32InputTests checks failed out of " << Checks << '\n';
        return 1;
    }

    std::cout << "Win32InputTests: all checks passed (" << Checks << " checks)\n";
    return 0;
}
