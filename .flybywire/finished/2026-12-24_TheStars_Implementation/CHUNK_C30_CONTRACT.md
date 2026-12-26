# Chunk Contract: Capture-Aware Viewport Input

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C30
## Advances Milestone: M9

### Scope

- Implement per-instance `Win32InputRouter` for right-drag look, wheel FOV, Esc capture release, Home reset, F1 UI visibility, Ctrl+O/Ctrl+S actions, and ImGui mouse/keyboard capture gating.
- Integrate accepted camera changes into the existing generator Render loop without adding the settings view.
- Add direct message/input-state tests and real shell input smoke coverage where practical.

### Inputs (must exist before starting)

- C29 is committed in `4ad1c6a`; Win32 shell and smoke tests pass.
- C05 `Camera`/`ViewportCameraState` units and conversion exist.
- Root CMake auto-discovers generator infrastructure sources while excluding the ImGui DX11 backend.

### Outputs (must be created/changed)

- `src/Infrastructure/Generator/Win32InputRouter.h/.cpp`
- C30 integration updates to `Win32Window.cpp` and `Composition.cpp` only where required.
- `tests/Infrastructure.Tests/Win32InputTests.cpp` and minimal test CMake for the input test target.
- No settings view, presenter, persistence, or style changes.

### Constraints

- RMB press/drag applies only over the viewport with no ImGui mouse capture. Mouse deltas immediately adjust yaw/pitch; wheel adjusts FOV 20–100 degrees. No camera translation.
- Esc releases RMB capture; Home resets camera to defaults; F1 toggles UI visibility; Ctrl+O/Ctrl+S emit scoped actions only when ImGui does not want keyboard.
- ImGui `WantCaptureMouse`/`WantCaptureKeyboard` and text input suppress corresponding viewport actions. Mouse capture uses Win32 capture APIs with symmetric release.
- No global mutable input state, process hooks, or CWD/DPI/environment changes. Input state lives in the generator instance.
- Default `RenderSettings` remain supported by the completed renderer. No new renderer feature code.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: no process hooks or global state; Win32 mouse capture is scoped to the generator HWND and released on all exits.
- **Hot-path allocation**: input dispatch and camera updates perform no heap allocation.
- **Resource symmetry**: mouse capture and per-instance input resources release on blur/destroy/shutdown.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Direct tests cover press/drag/release, bounds, capture gating, wheel clamps, shortcuts, focus loss, and repeated input without allocations.
- Real shell smoke verifies no regression in window/resize/black output and input routing initialization.
- Run version scenarios and dependency/native audits.
- Clean temporary outputs/caches and preserve existing validation/export images.

### Rollback

- Revert C30 input files and its Win32Window/Composition/test changes.
