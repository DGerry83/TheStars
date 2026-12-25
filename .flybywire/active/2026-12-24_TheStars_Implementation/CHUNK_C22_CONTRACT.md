# Chunk Contract: Minimal External Renderer Consumer and Expanded Validation

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C22
## Advances Milestone: M6

### Scope

- Add `examples/MinimalD3D11` as an external-style C++ consumer using public Core/D3D11 renderer APIs and the source repository's catalog-loading Infrastructure without generator code.
- Load, validate, render, and read back `RealSky.bin`, `hyg_v42_tycho2_250k.bin`, and `hyg_v42_tycho2_400k.bin` at 1920×1080.
- Extend `D3D11RendererTests.cpp` with real-catalog content/state/statistics checks.
- Write a viewable BMP from the example using standard C++ so validation needs no WIC, ImGui, or generator dependency.
- Complete M6 with Debug/Release and external package verification.

### Inputs (must exist before starting)

- C21 is committed in `cabec14`; public additive renderer passes 142 focused checks.
- Expanded catalogs and `EXPANDED_SKY_SCHEDULE.md` are committed in `6a41dfe` and its parent package commit.
- All three catalogs pass the Python validator and contain 492 heroes.
- D3D11 test linkage already covers `D3D11*Tests.cpp`.

### Outputs (must be created/changed)

- `examples/MinimalD3D11/CMakeLists.txt`
- `examples/MinimalD3D11/main.cpp`
- `examples/MinimalD3D11/README.md`
- C22 extensions to `tests/Infrastructure.Tests/D3D11RendererTests.cpp`
- Minimal root CMake updates for the example target `TheStarsMinimalD3D11`.
- Validation images/reports under ignored `build/` only.

### Constraints

- Example uses caller-created D3D11 device/immediate context and render target, explicit `SetCatalog`, `ResizeTarget`, and `Render`, with no generator/UI code or global renderer state.
- Catalog loading uses `StrcCatalogRepository`/`WindowsFileSystem` through the existing source Infrastructure target; the renderer consumer itself includes only public Core/D3D11 interfaces plus the example's file-loading adapter.
- Use Off/Linear/Classic for C21's explicit presentation guard. Do not bypass that guard.
- CLI: `TheStarsMinimalD3D11.exe [catalog.bin] [output.bmp]`. Default input is `assets/catalogs/RealSky.bin`; default output is `build/minimal-realsky.bmp`. Reject invalid arguments and I/O/render failures with nonzero status.
- Write a valid top-left 24-bit or 32-bit BMP from checked readback pixels using standard C++; no WIC/DirectXTex/stb dependency.
- For each real catalog verify expected count (109,400/250,000/400,000), hero count 492, successful repository validation, nonzero visible/catalog counts, non-background pixels, valid frame sequence, and unchanged caller state.
- Render each expanded catalog at 1920×1080 and record output size/nonzero pixels/elapsed time without making hardware-independent performance claims.
- Expanded catalog reports retain the Tycho-2 CC BY-NC 3.0 IGO noncommercial notice in example/docs.
- Do not modify Cinematic Shaders. Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: no global OS mutation or renderer state.
- **Hot-path allocation**: no new renderer allocation in steady state; example readback/BMP allocation occurs only on explicit output.
- **Resource symmetry**: example/test releases device/target/staging/readback resources on every failure path.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Run focused renderer tests for all three real catalogs at 1080p; verify counts, content, deterministic repeated output, and caller-state restoration.
- Run `TheStarsMinimalD3D11` on all three catalogs and write three BMPs under `build/renderer-validation/`; independently inspect BMP dimensions/signature/content.
- Run a clean Release install/external package consumer using public D3D11 APIs and confirm no generator/UI/JSON dependency is required by the renderer.
- Run version scenarios and Core/D3D11 dependency audits.
- Keep validation images under ignored `build/renderer-validation/` for user inspection; remove other temporary outputs/caches.
- Completion satisfies expanded C22/M6 gate and supplies a user-visible renderer-validation deliverable.

### Rollback

- Revert C22 example/test/CMake files and remove validation outputs. Preserve C21 renderer and all catalog assets.
