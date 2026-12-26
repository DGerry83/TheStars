# Chunk Contract: Additive D3D11 Star Renderer

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C21
## Advances Milestone: M6

### Scope

- Implement public catalog upload, target sizing, and real-time additive star rendering using C19 resources and C20 shader blobs.
- Add portable coordinate rotation and star-projection helpers required for catalog metadata and visible-star accounting.
- Implement scoped capture/restoration of all touched D3D11 state on success and every early return.
- Add WARP render/readback tests for projection, Gaussian output, overlap, rotation, sizing, invalid inputs, empty catalogs, and state restoration.
- Do not add bloom/tonemapping, cubemap export, GPU timestamps, or UI.

### Inputs (must exist before starting)

- C20 is committed in `40d9103`; shader blobs and exact layouts are verified.
- C19 public renderer/factory/lifetime contracts are implemented.
- C02-C06 Core contracts and C10 immutable snapshot semantics are available.
- `reference/08-native-interop.md` applies.

### Outputs (must be created/changed)

- `src/Core/Rendering/CoordinateTransform.h/.cpp`
- `src/Core/Rendering/StarProjection.h/.cpp`
- `src/Infrastructure/Rendering/D3D11/D3D11RenderStateScope.h/.cpp`
- C21 extension of `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` and resource factory only where required.
- `tests/Infrastructure.Tests/D3D11RendererTests.cpp`
- Minimal test CMake update generalizing D3D11 test linkage to `D3D11*Tests.cpp`.

### Constraints

- Public C++ GPU catalog record is 48 bytes with static offsets matching C20. `StarSplatConstants` is 96 bytes with every C20 field offset statically asserted.
- `SetCatalog(const Catalog&)` validates and uploads on explicit change, creates/resizes structured buffer/SRV as needed, accepts empty catalogs, and preserves the previous GPU catalog on validation/upload failure.
- `ResizeTarget(width,height)` validates nonzero dimensions and records target geometry. `Render` rejects mismatched/invalid caller targets rather than allocating during steady-state rendering.
- Use immediate context only. No deferred context, process-global mutation, global mutable state, or hidden device acquisition.
- `Render` uses `DrawInstanced(6, starCount, 0, 0)`, no input layout/VB/IB, VS catalog `t0`/constants `b0`, one/one RGB blending, alpha preservation, and the existing caller RTV. It does not clear or overwrite unrelated caller pixels.
- C21 verifies Off/Linear output without bloom. C23 completes the remaining presentation options.
- Capture/restore RTV/DSV, blend/factor/mask, depth, raster/viewports, VS/PS shaders and their touched resources, and IA state. Release every captured COM reference.
- No steady-state render heap allocations. Constant-buffer updates reuse mapped resources; statistics use fixed values.
- Device removal and resource failures return distinct stable errors with platform codes and restore state.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: none changed.
- **Hot-path allocation**: zero heap allocation after SetCatalog/ResizeTarget and first-use initialization.
- **Resource symmetry**: RAII/scoped guards release every shader/buffer/view/query/handle on all paths.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- WARP readback tests cover centered known stars, behind/off-camera culling, correct top-left Y convention, catalog rotation order, angular tangent sizing, legacy pixels, finite guards, exposure/flux, and empty sky.
- Two coincident stars must preserve both contributions; no race-related lost energy.
- State tests poison every touched state and verify exact restoration after success and early errors.
- Repeated render calls preserve pixels/statistics contracts without increasing allocation counts or resource refcounts.
- Run version scenarios, Release install/external consumer using the public renderer, and dependency audits.
- Clean temporary outputs/caches.

### Rollback

- Revert only C21 coordinate/projection/renderer/state-scope/tests/CMake changes. Preserve C19/C20 contracts and shaders.
