# Chunk Contract: Classic Composite and Output Options

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C23
## Advances Milestone: M7

### Scope

- Add the internal linear HDR star target, classic thresholded bloom composite, Off/ACES tonemapping, and Linear/sRGB output transform.
- Implement optional manual extinction/dimming preview factors without claiming an atmosphere or solar simulation.
- Replace C21's Off/Linear-only restriction for supported classic presentation while retaining an explicit Soft HDR guard until C24.
- Add parameterized render/readback tests and preserve caller state/resources. Do not add Soft HDR, cubemaps, or UI.

### Inputs (must exist before starting)

- C22 is committed in `0ef304c`; public additive renderer and real-catalog validation pass.
- C19 resource factory and C20 shader build system are available.
- Source `StarfieldPass2.hlsl` is a read-only algorithm reference.

### Outputs (must be created/changed)

- `shaders/Fullscreen.hlsl`
- `shaders/ClassicComposite.hlsl`
- C23 updates to `shaders/ShaderLayout.hlsli` and `cmake/shaders.cmake` for shared fullscreen/classic blobs.
- C23 updates to `D3D11Renderer.cpp`, resource factory/state scope if required.
- C23 updates to `tests/Infrastructure.Tests/D3D11RendererTests.cpp`.
- Public renderer comment update for supported classic presentation.

### Constraints

- Star splat writes into a reusable `R11G11B10_FLOAT` HDR target. Classic composite reads that target and writes the caller RTV without clearing unrelated content.
- Classic bloom uses the source's thresholded separable Gaussian taps, actual linear threshold/intensity, and source UI-to-linear mappings from C05.
- Off/ACES and Linear/sRGB are independent options. Consumers can retain linear HDR output. No double gamma is applied.
- Standalone extinction/dimming controls are manual multipliers. Strength 0 is Off; use documented `1/(1+strength)` attenuation for each enabled preview factor, combined multiplicatively. Do not use screen-center-as-atmosphere approximation.
- Composite alpha preserves caller destination alpha. All intermediate/caller state is restored on every path.
- Target resources are created on ResizeTarget, not per frame. No steady-state heap allocation or global mutable state.
- Keep Soft HDR explicitly rejected with InvalidInput until C24. Classic becomes fully supported, including bloom intensity 0.
- `TheStars::D3D11` remains Core + system graphics only, with no d3dcompiler runtime dependency.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: none changed.
- **Hot-path allocation**: zero steady-state allocations after ResizeTarget and catalog changes.
- **Resource symmetry**: HDR texture/views/shaders/CB/sampler state have RAII rollback and state restoration on all paths.

### Verification

- Build Debug/Release with zero errors and warning-free fxc compilation; verify reflected constant layouts and blob symbols.
- Full CTest passes, including C21/C22 regression coverage.
- Parameterized readback verifies Off/ACES, Linear/sRGB, bloom disabled/threshold/intensity, exposure, extinction/dimming Off and enabled, background/alpha preservation, resize behavior, and state restoration.
- Verify angular/legacy PSF, overlap, and real/expanded catalog rendering remain correct.
- Run version scenarios, Release install/external consumer, allocation/refcount/dependency audits, and clean temporary outputs/caches.

### Rollback

- Revert only C23 shader/renderer/test/CMake changes. Preserve C22 validation assets and C21 base renderer behavior through tests.
