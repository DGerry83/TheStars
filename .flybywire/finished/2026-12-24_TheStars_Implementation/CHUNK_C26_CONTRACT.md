# Chunk Contract: Cubemap Face Rendering

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C26
## Advances Milestone: M8

### Scope

- Add explicit public cubemap-face rendering and float RGBA readback to `D3D11Renderer` using the current immutable catalog and render settings.
- Implement the six approved fixed 90° camera bases and preserve active renderer geometry/catalog/state after each export call.
- Add orientation, seam, readback, failure, and real-catalog tests. Do not add WIC or Application inheritance.

### Inputs (must exist before starting)

- C25 is committed in `0b654b1`; complete renderer and native safety checks pass.
- Expanded C22 assets and validation images are present.
- `EXPANDED_SKY_SCHEDULE.md` render/licensing requirements apply.

### Outputs (must be created/changed)

- `include/TheStars/D3D11/RenderTarget.h` additions for `CubemapFace` and explicit `ImagePixels` values.
- Public `D3D11Renderer.h` face-render declaration/comment.
- C26 renderer/readback implementation in `D3D11Renderer.cpp`; resource factory/scope changes only if a new touched state requires them.
- `tests/Infrastructure.Tests/D3D11CubemapTests.cpp`
- Minimal test CMake include/link support if required by the new test.

### Constraints

- Face order and bases: +X, −X, +Y, −Y, +Z, −Z, including the source's +Y orientation correction. Use exact documented right/up/forward vectors.
- Public face rendering accepts face enum and square face size from the approved export set (256/512/1024/2048/4096) and returns explicit `ImagePixels` with width, height, and tightly packed float RGBA.
- Use the renderer's current catalog and supplied render settings. Catalog rotation and all presentation settings apply identically to viewport and cubemap rendering.
- Export calls may allocate/read back explicitly, but must not alter the current catalog, recorded viewport geometry, caller state, or steady-state Render behavior after completion.
- No Application base class or dependency enters `TheStars::D3D11`; C28 may use a generator-side adapter.
- Handle readback Map/Unmap, device removal, unsupported size, invalid face, and allocation failure with stable results and no partial image.
- No global OS mutation, global mutable renderer state, or real GPU reset.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Resource Checklist

- **Process-global state**: none changed.
- **Hot-path allocation**: cubemap readback allocations occur only on explicit export calls; steady-state viewport Render remains allocation-free.
- **Resource symmetry**: temporary target/staging resources and maps release on all paths; state scopes restore caller state.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- For each face, render known directions and verify the intended face receives non-background output with correct top-left orientation.
- Test shared-edge directions for continuity without dropped/duplicated stars, repeated output determinism, and unchanged renderer state/geometry after export.
- Render all six faces of `RealSky.bin` at 256×256 and validate content. Include the expanded 250k/400k catalogs in focused readback validation at 1080p through the existing renderer tests or explicit cubemap sampling without claiming performance.
- Run version scenarios, Release install/external consumer using face rendering, and dependency/native audits.
- Clean temporary outputs/caches and preserve existing validation images.

### Rollback

- Revert only C26 public/renderer/test/CMake additions. Preserve C25 renderer safety and all assets.
