# Chunk Contract: D3D11 Public Contract and Resources

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C19
## Advances Milestone: M6

### Scope

- Define the public instance-owned `D3D11Renderer`, native `RenderTarget`, and `RenderStatistics` contracts for external real-time consumers.
- Convert `TheStarsD3D11` from interface scaffolding to a concrete static library using only Core and system D3D11/DXGI.
- Implement rollback-safe native resource creation primitives needed by the renderer; shader blobs and rendering behavior arrive in C20/C21.
- Add native construction/resource failure tests and package-consumer verification. Do not implement shaders, rendering, WIC, ImGui, or Application coupling.

### Inputs (must exist before starting)

- M5 is complete at `3c84c73`; Core catalog/settings/camera/result contracts are stable.
- Bootstrap `TheStars::D3D11` interface target and package consumer checks are green.
- `reference/08-native-interop.md` applies to initialization and future per-frame rendering.

### Outputs (must be created/changed)

- `include/TheStars/D3D11/D3D11Renderer.h`
- `include/TheStars/D3D11/RenderTarget.h`
- `include/TheStars/D3D11/RenderStatistics.h`
- `src/Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h/.cpp`
- `tests/Infrastructure.Tests/D3D11ResourceTests.cpp`
- Minimal root/test/packaging CMake updates for concrete D3D11 library and tests.

### Constraints

- Public API uses `namespace TheStars` and explicit caller-owned D3D11 device/immediate-context/target pointers. The renderer does not acquire a device from arbitrary textures.
- Renderer construction is a fallible factory operation returning `Result<std::unique_ptr<D3D11Renderer>>`; instances own only their internal resources and are non-copyable.
- Public rendering accepts immutable catalog snapshots, camera, render settings, and caller render target. Catalog upload occurs on explicit catalog changes rather than every frame.
- `RenderTarget` describes a non-owned caller RTV and dimensions. `RenderStatistics` contains fixed timing/count fields with validity flags and no dynamically growing per-frame containers.
- `D3D11ResourceFactory` uses RAII and named stages for native objects; every partial initialization path releases all acquired resources exactly once.
- `TheStarsD3D11` links `TheStarsCore` plus system graphics libraries only. No ImGui, WIC, JSON, Application, generator, KSP, or Unity dependency.
- No process-global mutations, global mutable renderer state, deferred contexts, or per-frame heap allocation in the public contract.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: no process-global OS or graphics mutation.
- **Hot-path allocation**: public rendering must permit zero steady-state heap allocations after catalog/target/settings resource changes.
- **Resource symmetry**: every factory resource has scoped destruction on success, teardown, and each failed construction stage.

### Verification

- Configure/build Debug and Release with zero errors and run full CTest.
- Resource tests cover null device/context rejection, valid factory construction, representative buffer/texture/view/state creation, and forced invalid-request failure without leaked resources.
- Run version scenarios, Release install, and an external `find_package` consumer that includes public headers, creates the API types, links `TheStars::D3D11`, and runs.
- Audit Core and D3D11 includes/link libraries for forbidden dependencies.
- Clean temporary outputs/caches.

### Rollback

- Revert only C19 public D3D11 headers, resource factory/tests, and C19 CMake changes; restore interface D3D11 target if conversion cannot pass.
