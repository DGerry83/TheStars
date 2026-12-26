# Chunk Contract: Cubemap Export Use Case

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C28
## Advances Milestone: M8

### Scope

- Define Application `ICubemapRenderer` and implement an Infrastructure adapter around public `D3D11Renderer::RenderCubemapFace` without adding Application dependencies to the D3D11 target.
- Implement `ExportRequest`, `ExportReport`, and `ExportCoordinator` for six named PNG faces, optional complete recipe, overwrite policy, progress callbacks, and deterministic metadata.
- Add use-case failure tests and a real D3D11/WIC six-face export. Do not add UI or worker jobs.

### Inputs (must exist before starting)

- C26 is committed in `b276b55`; public face rendering/readback is verified.
- C27 is committed in `64ca889`; `IImageEncoder` and atomic WIC PNG output are available.
- C18 `IRecipeRepository` and complete recipe schema are available.

### Outputs (must be created/changed)

- `src/Application/Export/ICubemapRenderer.h`
- `src/Application/Export/ExportCoordinator.h/.cpp`
- `src/Infrastructure/Export/D3D11CubemapRenderer.h/.cpp` adapter.
- `tests/Application.Tests/ExportTests.cpp`
- Minimal root/test CMake updates required by the adapter/export integration.
- Real export outputs under ignored `build/` only.

### Constraints

- `ICubemapRenderer` uses graphics-neutral `ImagePixels`, `CubemapFace`, and `RenderSettings`; `D3D11Renderer` does not inherit it. The adapter delegates the current catalog's face rendering.
- Export request captures output folder, catalog display name/ID, face size, PNG format, include-recipe flag, overwrite flag, render settings, and optional complete recipe snapshot.
- Face order/names are +X, −X, +Y, −Y, +Z, −Z with suffixes `PX`, `NX`, `PY`, `NY`, `PZ`, `NZ`. Filenames use a sanitized catalog name and `.png`; recipe uses `.recipe.json`.
- Validate all inputs before rendering. Refuse duplicate output paths and unsafe filenames. Create the selected output directory when needed.
- Encode each face through `IImageEncoder` with atomic file behavior. On failure, preserve previous file bytes and report the exact face/path; do not return a successful partial report.
- Provide scoped progress callbacks with current face/count/path. No event bus or global state.
- Optional recipe writes the complete versioned recipe through `IRecipeRepository` with the same overwrite policy.
- `TheStars::D3D11` remains Core + system graphics only; adapter lives in Infrastructure and may link the public renderer.
- No UI, global OS mutation, or per-frame allocation changes. Explicit export allocations are permitted.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Resource Checklist

- **Process-global state**: none changed.
- **Hot-path allocation**: export-only allocations; steady-state Render remains allocation-free.
- **Resource symmetry**: adapter/render/readback/WIC/files use RAII and existing atomic cleanup on every path.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Application tests use fake renderer/encoder/recipe to verify call order, names, settings/snapshots, overwrite, progress, recipe inclusion, and exact failure propagation without partial success.
- Run a real export of `RealSky.bin` at 256×256 through D3D11Renderer + WIC; validate all six PNG signatures/dimensions/content and recipe round-trip where applicable.
- Verify repeated export determinism, no-overwrite protection, previous-file preservation, and no temporary artifacts.
- Run version scenarios, Release install/package checks, and dependency audits; public D3D11 package remains independent of the adapter.
- Clean temporary outputs/caches and preserve existing validation images.
- Completion closes M8 and unblocks the interactive generator in C29.

### Rollback

- Revert C28 interface/coordinator/adapter/tests/CMake changes and remove real export outputs. Preserve C26/C27 implementations.
