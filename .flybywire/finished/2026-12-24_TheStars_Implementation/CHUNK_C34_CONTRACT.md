# Chunk Contract: Dear ImGui Starfield View and Generator Integration

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C34
## Advances Milestone: M9

### Scope

- Implement the passive Dear ImGui generator view with menu, Starfield/Export/Performance tabs, and approved catalog/render/main/advanced settings order.
- Implement native Win32 file/folder dialogs and complete generator composition using C33 presenter and public D3D11 renderer.
- Restore or load the real sky, publish catalog changes to the viewport, apply camera/render settings, and persist settings/session on clean exit.
- Add interactive preview/smoke validation and a retained preview capture. Do not add worker generation or GPU timing yet.

### Inputs (must exist before starting)

- C33 is committed in `0b34998`; presenter/view-state contract is implemented and tested.
- C29-C32 shell/input/style/persistence are complete.
- C23-C28 presentation and cubemap export are complete.
- Bundled `RealSky.bin` and expanded assets are present.

### Outputs (must be created/changed)

- `src/Infrastructure/Generator/ImGuiGeneratorView.h/.cpp`
- `src/Infrastructure/Generator/Win32FileDialog.h/.cpp`
- C34 updates to `src/Composition.h/.cpp`, `Win32Window.cpp`, `Win32InputRouter.h/.cpp`, and main only where required for integration.
- Generator view/integration tests and smoke updates in `tests/`; minimal CMake changes.
- `README.md` current usage section and `examples/MinimalD3D11/README.md` link only if useful.
- Retained validation capture/report under ignored `build/generator-validation/`.

### Constraints

- The active sky is always rendered; there is no enable/disable starfield toggle.
- Layout follows approved 1600×900 window, 28 px menu, 24 px status, full remaining viewport, and resizable 380 px (320–520) right panel. Starfield order is Star Catalog, Rendering, Main Generation, Advanced Generation.
- Use C31 strings/style/fonts exactly, including semibold accent headings and custom 1 px focus outline. Respect ImGui mouse/keyboard capture and panel-aware viewport bounds.
- Implement catalog load/save/save-as/new/delete, read-only protect/unlock confirmation, rendering controls, generation controls, explicit Generate, export controls, and performance values available from the current renderer. No GPU timing claims before C37.
- C34 generation/export may run synchronously through presenter; C35/C36 replaces generation execution with the responsive worker without changing view behavior.
- Composition loads versioned settings/session from `%APPDATA%/TheStars`, uses the bundled real-sky fallback, and saves on clean exit. Tests override APPDATA to isolated directories without changing the user's real files.
- Native dialogs return C33 `Cancelled` on user cancellation and show actionable errors on failures.
- Renderer catalog upload occurs only when the active snapshot changes. Render and input loops preserve native state and allocate no steady-state renderer memory.
- No KSP/Unity, global mutable state, runtime shader compiler, external UI assets, or ImGui dependency outside generator targets.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: APPDATA is read only; COM/window/DPI state remains scoped; no global hooks or environment mutations.
- **Hot-path allocation**: no steady-state renderer allocation; UI view state is reused or its allocation cost documented outside the renderer hot path.
- **Resource symmetry**: dialogs, COM, native handles, renderer/catalog resources, and preview capture release on all paths.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Real shell smoke loads the real sky and verifies non-background content, panel/tab/settings visibility, camera navigation, no starfield toggle, session save/restore, and clean shutdown without touching real APPDATA.
- Exercise render setting changes, procedural generation, catalog save/load, and export entry points through presenter without bypassing public APIs.
- Capture and inspect a real preview BMP under `build/generator-validation/` and record window/render/session results.
- Run interactive external-input sessions, version scenarios, Release install/package checks, and native/dependency audits.
- Clean temporary outputs/caches except retained validation capture/report; preserve C22/C28 images/exports.
- Completion closes M9 and supplies the first interactive generator checkpoint before responsive worker integration.

### Rollback

- Revert C34 view/dialog/composition/input/test/doc changes and remove validation capture. Preserve C33 presenter and previous renderer behavior.
