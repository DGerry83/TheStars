# Chunk Contract: Shader Build and Star Splat HLSL

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C20
## Advances Milestone: M6

### Scope

- Add reliable `fxc` discovery and build-time Shader Model 5.0 compilation for the additive star-splat pipeline.
- Define the shared HLSL catalog/camera/render layout and produce vertex/pixel shader bytecode plus embeddable C++ arrays.
- Implement projection, catalog XYZ rotation, angular/legacy Gaussian PSF sizing, exposure, and flux-conserving star primitives.
- Compile and inspect shaders without implementing renderer dispatch or bloom.

### Inputs (must exist before starting)

- C19 is committed in `b503c75`; concrete independent D3D11 target and resource factory exist.
- C02/C03/C05 define math, catalog, camera, and render units.
- `fxc.exe` is on `PATH` from Windows SDK 10.0.26100.0.
- Source HLSL `StarfieldPass1.hlsl` and `StarfieldVS.hlsl` are read-only references.

### Outputs (must be created/changed)

- `cmake/shaders.cmake`
- `shaders/ShaderLayout.hlsli`
- `shaders/StarSplat.vert.hlsl`
- `shaders/StarSplat.pixel.hlsl`
- Build-generated shader blobs/C++ include arrays under `build/`, not source control.
- Minimal CMake updates adding shader outputs/dependencies to `TheStarsD3D11`.
- Remove `shaders/.gitkeep` after real shaders exist.

### Constraints

- Use Shader Model 5.0 vertex and pixel shaders with a structured catalog buffer. No compute `RWTexture2D +=` accumulation.
- Draw additive-blended instanced primitives; the CPU renderer will supply six vertices per star without an index buffer. One/one blending belongs to C21.
- HLSL `StarData` preserves the documented 48-byte field order: source ID, distance, spectral, flags, direction XYZ, apparent magnitude, RGB, temperature.
- Constant buffer layout must be explicitly 16-byte aligned and mirrored by C21 with static assertions. Include camera basis, vertical FOV, aspect, target dimensions, exposure, catalog rotation, star-size mode, angular arcminutes, and legacy pixels.
- Angular sigma converts arcminutes to pixels using target height and vertical FOV. Legacy sigma remains screen pixels. Apply finite guards and documented 0.5–100 px clamps.
- Gaussian PSF uses normalized flux and a 3.5-sigma footprint. Cull behind-camera/outside-margin stars deterministically.
- Pixel coordinates use top-left origin and the C05 right-handed camera basis. Rotation applies X, then Y, then Z.
- No bloom, tonemapping, compute race, KSP/Unity, external runtime shader files, or generator dependencies.
- Shader compilation failures must fail the build with the shader/stage diagnostic.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Verification

- Configure/build Debug and Release with zero errors; both HLSL shaders compile with `fxc` without warnings.
- Inspect generated blob symbols/sizes and confirm they are available to `TheStarsD3D11` compilation without source-tree generated files.
- Run full CTest and version scenarios.
- Use shader reflection or disassembly to verify structured-buffer input, constant-buffer layout, and VS/PS entry points. Validate angular/legacy math against documented formulas in the shader source/build review.
- Audit target dependencies and clean temporary outputs/caches.

### Rollback

- Revert only C20 shader/CMake files and generated shader outputs; preserve C19 native API/resources.
