# Chunk Contract: Soft HDR Bloom Pipeline

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C24
## Advances Milestone: M7

### Scope

- Implement Soft HDR prefilter/downsample, horizontal blur, vertical blur, upscale, and final composite using the C23 HDR/output pipeline.
- Create all intermediate resources on ResizeTarget with strong-commit rollback.
- Remove C23's Soft HDR guard and add parameterized Soft HDR readback/reflection/regression tests.
- Do not add cubemaps, UI, or GPU timing.

### Inputs (must exist before starting)

- C23 is committed in `6c09466`; classic HDR/composite/output path and tests pass.
- C19/C20 resource factory, fullscreen shader, and shader bundle tooling exist.
- Source `StarfieldPrefilter.hlsl`, `StarfieldBlurX.hlsl`, `StarfieldBlur.hlsl`, `StarfieldUpscale.hlsl`, and `StarfieldPass2Soft.hlsl` are read-only references.

### Outputs (must be created/changed)

- `shaders/SoftPrefilter.hlsl`
- `shaders/BlurX.hlsl`
- `shaders/BlurY.hlsl`
- `shaders/Upscale.hlsl`
- `shaders/SoftComposite.hlsl`
- C24 updates to shared shader layout/build files and `CMakeLists.txt` for the Soft HDR bundle.
- C24 updates to `D3D11Renderer.cpp`, resource factory/state scope if required, public renderer comment, and `D3D11RendererTests.cpp`.

### Constraints

- Soft HDR sequence is prefilter/downsample -> horizontal blur -> vertical blur -> upscale -> composite, with half-resolution blur intermediates and full-resolution final bloom.
- Preserve source soft-bloom threshold/knee/blur/upscale behavior while using C23's direct canonical linear settings, single exposure application, independent ACES/sRGB, and manual preview factors.
- Reuse the C23 fullscreen VS and 48-byte composite constants where practical. Additional prefilter/blur constants must have explicit 16-byte layouts, C++ static assertions, and reflected verification.
- All intermediate textures use `R11G11B10_FLOAT` and are allocated/resized only by ResizeTarget. A failure leaves the previous complete resource set and geometry intact.
- `Render` branches explicitly between Classic and SoftHdr. No bloom-mode guard remains after Soft HDR succeeds.
- No caller-target clear, steady-state heap allocation, global mutable state, UAV compute race, d3dcompiler runtime dependency, or Application/UI coupling.
- Restore every touched state on every pass and early return.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: none changed.
- **Hot-path allocation**: zero steady-state allocations after resource/catalog changes.
- **Resource symmetry**: all intermediate resources and shader objects are RAII-owned with complete construction rollback and state restoration.

### Verification

- Build Debug/Release with zero errors; compile all Soft HDR shaders warning-free and verify blob symbols/layouts/bindings through reflection/disassembly.
- Full CTest passes, including existing C21-C23 and real/expanded catalog regressions.
- Parameterized tests cover Soft HDR Off/ACES and Linear/sRGB, threshold/intensity, halo presence, resize/reuse, caller background/alpha, state restoration, allocation/refcount stability, and Classic-vs-Soft explicit branch behavior.
- Run version scenarios, Release install/external consumer using Soft HDR, and dependency audits.
- Clean temporary outputs/caches and preserve C22 validation images.

### Rollback

- Revert only C24 Soft HDR shader/renderer/build/test changes. Restore C23's explicit SoftHdr guard if the pipeline cannot verify.
