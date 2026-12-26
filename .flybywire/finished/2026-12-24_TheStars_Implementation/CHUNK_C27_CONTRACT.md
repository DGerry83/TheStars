# Chunk Contract: WIC PNG Encoder

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C27
## Advances Milestone: M8

### Scope

- Move graphics-neutral `ImagePixels` and `CubemapFace` declarations into a Core `Image.h` included by the existing D3D11 public header without changing their names/values.
- Define Application `IImageEncoder` and implement atomic PNG output through Windows Imaging Component using C26 float RGBA pixels.
- Add WIC decode/format/failure/atomicity/COM-lifetime tests. Do not add export orchestration or UI.

### Inputs (must exist before starting)

- C26 is committed in `b276b55`; `ImagePixels` and `CubemapFace` are available and validated.
- C09 `IFileSystem` and checked atomic file behavior are available.
- Windows SDK WIC is installed.

### Outputs (must be created/changed)

- `include/TheStars/Core/Image.h` containing the existing graphics-neutral types; `RenderTarget.h` includes it without API changes.
- `src/Application/Export/IImageEncoder.h`
- `src/Infrastructure/Export/WicImageEncoder.h/.cpp`
- `tests/Infrastructure.Tests/WicEncoderTests.cpp`
- Minimal CMake include/link changes required by WIC.

### Constraints

- `IImageEncoder.EncodePng(path, image, overwrite)` returns `Result<None>` and uses no D3D11 type or dependency.
- Validate dimensions, packed RGBA size, finite values, output path, and overwrite policy before writing. Clamp finite float channels to [0,1] and convert to bytes with nearest rounding; renderer output-transform settings are already applied before this boundary.
- Encode PNG RGBA8 with WIC. Output is a valid top-left-origin PNG with correct dimensions and channel values.
- Use scoped COM initialization on the calling thread and RAII for WIC COM objects. Restore no process-global state and fail cleanly on COM apartment/init errors.
- Use a same-directory checked temporary output plus existing atomic-write behavior so failures preserve prior files and leave no temporary artifacts.
- No DirectXTex, stb, nlohmann, ImGui, KSP/Unity, global mutable state, or per-frame renderer path.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Resource Checklist

- **Process-global state**: no process-global mutation; COM initialization is scoped to the calling thread.
- **Hot-path allocation**: encoding occurs only on explicit export; no renderer hot-path changes.
- **Resource symmetry**: WIC COM objects, streams, temp files, and file handles release on every success/failure path.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- WIC tests decode generated PNGs and verify signature, dimensions, channel values, alpha, and deterministic repeated output.
- Cover non-finite/invalid image inputs, invalid paths, existing-output refusal, write failure, previous-file preservation, and temporary cleanup.
- Verify COM init/uninit and resource refcounts across repeated success/failure loops.
- Run version scenarios, Release install/external package checks, and dependency audits; Core/D3D11 remain free of WIC.
- Clean temporary outputs/caches and preserve validation images.

### Rollback

- Revert C27 Core image movement, encoder/interface/tests/CMake changes; restore C26 declarations if needed without changing public names.
