# Investigation Log: Star Zoom Softness Versus Cinematic Shaders
## Date: 2026-12-25
## Status: Root Cause Identified
## Type: Bug

### Symptom / Scope Profile

- **Primary Symptom / Goal**: The user reports that the original KSP implementation can zoom effectively indefinitely without losing star sharpness, while the generator appears to magnify an unsharp image. Preserve sharp stars during zoom and compare the implementations directly.
- **Error Messages**: None.
- **Reproduction Steps**: Load a real-sky catalog in the generator; leave default Angular star sizing; zoom using the mouse wheel and observe the Gaussian profile. Compare with Cinematic Shaders.
- **Conditions Required**: Generator default `StarSizeMode::Angular`, `AngularSigma=1.0 arcmin`; default 848-pixel-high viewport at 1600×900.
- **Alternative Manifestations**: Preview zoom stops at 20° FOV; extreme API FOV values clamp Gaussian sigma to 100 pixels.
- **Frequency**: Deterministic shader/projection behavior.

### Hypotheses Tested (bugs only)

| Hypothesis | Test Method | Result | Evidence |
|---|---|---|---|
| H1: The generator magnifies a fixed-resolution star texture | Inspect both star vertex/pixel shaders and shader resource bindings | Rejected | `shaders/StarSplat.pixel.hlsl:5-15` evaluates `exp(-0.5 * distanceSquared / sigmaSquared)` analytically from `SV_Position` and a no-interpolation star center. No star sprite texture is sampled |
| H2: Soft HDR upscaling is the source of the core softening | Compare star-splat path independently of bloom and inspect composite | Rejected as root cause | The star core is analytic before bloom. Soft bloom adds a separate blurred contribution, but does not explain the FOV-dependent core sigma. Existing C24 zero-intensity tests compare Soft/Classic star-only output |
| H3: Generator Angular sizing differs from current KSP behavior | Compare current `StarfieldPass1.hlsl`, C# setting defaults, and generator `ComputeSigmaPixels` | Confirmed | Current KSP `StarfieldPass1.hlsl:390-395` uses constant screen-space sigma, clamped to minimum 0.5; its C# value 0.00029 therefore resolves to 0.5 pixels. Generator `StarSplat.vert.hlsl:29-42` scales angular sigma inversely with `tan(FOV/2)` and clamps to 100 pixels |
| H4: Historical KSP angular mode explains indefinite sharp zoom | Inspect `c983fba^` before the star-shaping removal commit | Confirmed | Historical angular code computed pixels-per-radian from FOV, but reset sigma to 0.5 when nonfinite or greater than 100. Generator instead clamps at 100, so extreme zoom produces a broad Gaussian rather than returning to a sharp core |
| H5: The generator preview supports effectively indefinite zoom | Inspect wheel input, setting descriptor, and camera validators | Rejected | `Win32InputRouter.h:20` and `SettingDescriptor.cpp:191` impose 20° minimum FOV; wheel subtracts 2° per notch. The public camera API itself permits any finite FOV in `(0, pi)` |
| H6: Current measured star profile violates its own Angular formula | Inspect existing WARP angular render tests and compute expected values | Rejected | Existing `D3D11RendererTests.cpp:1803-1841` verifies tangent-exact sigma and RMS scaling. At 848 px height and 1 arcmin, raw sigma is 0.213625 px at 60° (minimum-clamped to 0.5), 0.699477 px at 20°, 2.824873 px at 5°, 14.132975 px at 1°, and 141.333297 px at 0.1° (generator clamps to 100) |

### Root Cause (bugs only)

- **Technical Cause**: Two deliberate early-design choices do not satisfy the newly emphasized sharp-zoom requirement:
  1. The generator defaults to Angular Gaussian sizing, whereas the current KSP shader uses a constant screen-space sigma that resolves to 0.5 pixels. Generator stars therefore become softer as zoom begins; at the 20° preview limit the default sigma is approximately 0.70 pixels versus KSP's 0.5.
  2. The generator clamps extreme Angular sigma to 100 pixels. Historical KSP Angular code instead reset to 0.5 pixels above 100, and current KSP remains at constant pixel size. The generator also limits interactive zoom to 20°.
- **Location**: `shaders/StarSplat.vert.hlsl:29-42`; `src/Core/Rendering/StarProjection.cpp:48-55`; `include/TheStars/Core/RenderSettings.h:36-38`; `src/Infrastructure/Generator/Win32InputRouter.h:19-21`; `src/Core/Catalog/SettingDescriptor.cpp:191`.
- **First Appearance**: Angular sizing/shader clamp introduced by C20 commit `40d9103`; 20° viewport descriptor introduced by C05 commit `adecacd`; input clamp wired by C30 commit `684be44`.
- **Source Comparison**: Current Cinematic Shaders `2faf048` uses constant pixel sigma. Historical `c983fba^` uses Angular sizing with the 0.5-pixel fallback above 100. Commit `c983fba` removed that path in favor of the current constant-pixel behavior.

### Data Loss / Risk Assessment

- **Corruption Risk**: No catalog or settings corruption identified.
- **Affected State**: Render appearance, session FOV validation, and viewport navigation only.
- **Change Risk Level**: Medium because defaults, canonical UI/session camera bounds, shader/CPU projection parity, golden renders, and interactive navigation tests must remain synchronized.

### Fix / Feature Candidates

- **Candidate 1 (recommended): Match current KSP sharp-zoom behavior.** Default to Legacy 0.5-pixel analytic Gaussian, extend viewport/session FOV to a small positive minimum, and use multiplicative wheel zoom for usable control across the range. Keep Angular selectable. **Pros**: matches current KSP core sharpness; no star-shader algorithm change; direct deterministic parity and navigation tests. **Cons**: changes the approved default and constant-pixel stars do not grow angularly; descriptor/default/session tests and documentation need synchronized updates.
- **Candidate 2: Preserve Angular default and restore historical extreme-zoom fallback.** Extend zoom and return to 0.5 pixels when raw Angular sigma exceeds 100 instead of clamping to 100. **Pros**: retains normal Angular behavior and matches historical KSP extreme-zoom fallback. **Cons**: moderate zoom still softens by design and crossing the threshold causes a visible size/brightness discontinuity; does not match current KSP constant-pixel behavior.
- **Candidate 3: Design a new sharp-core Angular PSF.** Add a separate core/halo or adaptive profile. **Pros**: could retain angular extent with a sharper core. **Cons**: new visual model rather than restoring known KSP behavior; larger shader/performance/golden-test scope.

### Phase 0 Disposition

No production code changed during investigation. Candidate 1 is recommended for matching the current original implementation and the stated sharp-zoom requirement. Awaiting approval for Phase 1 architecture and frozen gates.
