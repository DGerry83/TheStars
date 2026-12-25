# Audit Report: Sharp Point-Source Default and 1° Preview Zoom
## Date: 2026-12-25
## Type: Bugfix

### Gate Verdicts

| Gate ID | Criterion | Verdict | Evidence |
|---|---|---|---|
| G1 | Fresh Legacy 0.5-pixel default across value/descriptor/UI/session | PASS | Core/presenter/session tests passed; real fresh-session Debug/Release runs saved `render.starSizeMode=1`, `legacyPixelSigma=0.5`; external installed consumer confirmed `RenderSettings{}` defaults |
| G2 | Multiplicative 1–100° wheel zoom, clamping, and 1° restoration | PASS | Input tests passed; real external wheel runs saved 57° after one notch, exact 1°/100° clamps, restored 1° then reached 2.78951° after 20 outward notches; schema v1 round-trip passed |
| G3 | Legacy 0.5-pixel CPU/GPU rendering across 60°/20°/1°; Angular retained | PASS | Parent direct Release WARP test: 332 checks, 0 failures; CPU sigma 0.5 and GPU buffers bit-identical across 60°/20°/1°, RMS 0.534973; Angular 1° differential RMS 2.1226; cubemap tests passed |
| G4 | Zero-error builds and full Debug/Release tests | PASS | Standard `build/windows-msvc` CTest 34/34 Debug (115.14s) and 34/34 Release (48.10s), including ShellSmoke and FolderDialogSmoke |
| G5 | Interfaces, existing preferences, artifacts, dependencies, unrelated behavior preserved | PASS | No public signature/HLSL/catalog/worker/dialog changes; existing seeded Angular session restored unchanged; real APPDATA hashes/sizes/mtimes unchanged; 13 retained hashes OK; package links unchanged |

### Session Verdict

- **Verdict**: CONTINUE
- **Reason**: All frozen gates PASS and the rebuilt runtime is ready for the requested user review.

### Frozen Gates Integrity

- [x] GATES.md exists and was frozen before implementation at `2026-12-25T13:28:40-05:00`.
- [x] GATES.md criteria, timestamp, and verdict cells were not modified after freezing.
- [x] Verdict evidence is separate in PROGRESS_LOG.md and this audit.

### Invariant Check Results

- [x] Public interfaces preserved: no function signature or public type shape changed; only the approved default initializer changed.
- [x] Shared state shape stable: session schema remains version 1.
- [x] Language/runtime compliance: C++20, existing HLSL, Python stdlib only.
- [x] Public utility function signatures stable: projection and renderer APIs unchanged.
- [x] Minimal change principle followed: no shader/worker/renderer/dialog edits; 14 focused production/test/doc files.
- [x] Layered dependency direction preserved and package link interfaces unchanged.

### Principles & Anti-Patterns Check

- [x] Existing value types and input router retain single responsibilities.
- [x] No platform dependency entered Core.
- [x] No global mutable state, new God Class, or leaky abstraction introduced.
- [x] Named zoom factor and canonical descriptor bounds avoid duplicated magic values in production.
- [x] Existing session preferences are respected without an ambiguous default-value migration.

### Bugfix Verification

- [x] Root cause addressed: fresh catalogs use fixed-pixel analytic point-source rendering.
- [x] Preview can now reach 1° with usable multiplicative control.
- [x] Angular remains available and its algorithm was not changed.
- [x] No collateral damage in full Debug/Release suites.
- [x] Before/after evidence and real external-input results are documented.

### Similar Bugs Sweep

- **Pattern Searched**: Angular default expectations, 20° bounds, additive 58° wheel expectations, FOV schema constraints, and fixed cubemap FOV.
- **Files Checked**: Core defaults/descriptors/validators, router, session schema/repositories, presenter, smoke, README, and renderer tests.
- **Findings**: All affected current behavior synchronized. Historical approved design and old chunk contracts intentionally remain unchanged; this session is the superseding user-approved contract. Cubemap 90° and Core Camera `(0, pi)` remain intact.

### Violations Found

None.

### Recommendations

Clear to proceed. Present the Release runtime for the user's default-behavior review before C37-C41.

### Parent Direct Verification

```text
TheStars Generator 0.1.0
D3D11RendererTests: checks=332 failures=0
legacyPointSourceSigmaSweep cpuSigma=0.5 fovDeg=60,20,1 gpuIdenticalAcrossFov=1
angularAtOneDegRmsSigma=2.1226
RealSky/250k/400k catalog renders: stateRestored=1 deterministic=1
```
