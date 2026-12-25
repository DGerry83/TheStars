# Chunk Contract: ImGui Pin and Win32 Shell

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C29
## Advances Milestone: M9

### Scope

- Acquire Dear ImGui `v1.93.1` at immutable commit `1ddd7ee13d12cf2663ca175141e38398fab39711` with offline source override support.
- Implement a DPI-aware Win32 window, D3D11 device/swap chain, caller-owned renderer integration, message loop, and scoped ImGui initialization.
- Update generator entry point/composition to support normal windowed startup, existing `--version`, and deterministic `--smoke` frames for automated verification.
- Add a real window/shell smoke test without implementing the settings view or viewport input yet.

### Inputs (must exist before starting)

- M8 is complete at `3c16331`; public renderer/export and native resource safety are green.
- Existing `src/main.cpp`, `AppConfig.h`, and `Composition.h/.cpp` provide version-only behavior.
- Dear ImGui tag/commit has been resolved and is reachable.
- `reference/08-native-interop.md` applies to window/device/COM/resource lifetime.

### Outputs (must be created/changed)

- `cmake/dependencies.cmake` with immutable ImGui acquisition and header-only/source target setup.
- `src/Infrastructure/Generator/Win32Window.h/.cpp`
- C29 updates to `src/Composition.h/.cpp`, `src/main.cpp`, and minimal root/test CMake for the shell.
- `Generator.ShellSmoke` CTest or equivalent real-process smoke coverage.
- No settings panel, input router, style module, or catalog UI in this chunk.

### Constraints

- Window defaults to 1600×900 with minimum 1024×640, per-monitor DPI awareness, title `TheStars Generator`, resize handling, and a black viewport.
- `Win32Window` owns its window, device, immediate context, swap chain, and RTV with explicit teardown. Public D3D11Renderer receives non-owning caller pointers.
- Win32 class registration and window handles use scoped RAII; no global mutable window state, hooks, environment/CWD/registry/DLL-path changes, or leaked handles.
- ImGui Win32/D3D11 backend lifetime is scoped and shut down in reverse order. No runtime shader compiler or external shader files are needed.
- Generator main thread uses COM MTA compatible with C27 WIC. Native file dialogs arrive in C34.
- `--version` preserves exact `TheStars Generator 0.1.0`. `--smoke` renders a small fixed number of real window frames and exits 0 without requiring user input. Invalid arguments return 2 with usage on stderr.
- `TheStars::Core` and `TheStars::D3D11` remain free of ImGui/WinUI/Application/Infrastructure coupling. ImGui belongs to generator composition/targets only.
- Dependency acquisition supports `FETCHCONTENT_SOURCE_DIR_IMGUI` and `FETCHCONTENT_FULLY_DISCONNECTED=ON` with an explicit local source tree.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: window class registration is scoped/unregistered; COM is scoped per thread; no other global OS state changes.
- **Hot-path allocation**: steady-state frame loop adds no renderer heap allocation; window/UI initialization allocations are confined to startup/resize.
- **Resource symmetry**: window/device/swap chain/RTV/ImGui backend objects have reverse-order release on all startup failures and shutdown.

### Verification

- Configure a clean isolated build with the exact ImGui commit; verify offline source override separately.
- Build Debug/Release with zero errors and run full CTest.
- Run real `TheStarsGenerator --smoke` in both configurations; verify fixed frame count, black viewport, expected window/client size, and clean exit without hangs.
- Verify `--version`, invalid arguments, resize/minimum-size handling, and no leaked window/device/COM resources.
- Run Release install/package checks and dependency audits; public renderer package remains ImGui-free.
- Clean temporary outputs/caches and preserve existing validation/export images.

### Rollback

- Revert C29 dependency/window/composition/entry/CMake changes and restore version-only generator behavior if the shell cannot verify.
