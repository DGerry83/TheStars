# Audit Report: Rendering Optimization A/B Program — Phase 3 Final Audit

## Date: 2026-12-26
## Type: Feature Program Final Audit (Phase 3)
## Baseline and HEAD Audited

- Cumulative diff baseline: `79a0069` (`build(release): package TheStars 0.1.0`).
- Audited HEAD: `e4eb31c52ead0b4c2267f0f685c71a2024a66e45` (`perf(renderer): skip zero intensity soft bloom work`). `origin/main` is also at `e4eb31c` (all accepted production source and experiment log commits through E7 are committed and pushed).
- Accepted experiments: E1 (`711f794`), E2 (`ba7002b`), E6 (`c5de62f`), E7 (`e4eb31c`) — plus E0 baseline/custom benchmark controls (`700c0bd`). Reverted experiments: E3, E4, E5 (log-only commits `3a16b80`, `fb426a4`, `68c468b`).
- Blocking defects found: **0**. Production source files were **not modified** during this audit. No commits and no pushes were performed. Frozen `GATES.md` was **not modified**.

## Frozen Gates Re-verification

- `GATES.md` SHA-256 is `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` — identical to the value frozen at program start and unchanged through every experiment and this audit. Its internal table rows still read `PENDING` by design because the freeze rule forbids editing the file after approval; gate verdicts are recorded here and in `PROGRESS_LOG.md` per the frozen protocol.
- Gate criteria themselves were never altered, narrowed, or relaxed -> none are `INVALID`.

### Gate Verdicts (Per Frozen Taxonomy: PASS / FAIL / INVALID)

| Gate | Verdict | Raw evidence and basis |
|---|---|---|
| **G1** Baseline timings and reference pixels recorded at 1080p, 2560×1440, and 4K with enough repeated samples to characterize run-to-run noise | **PASS** | E0 baseline retained under `build/optimization-ab/baseline/` (`hardware/repeat_{1,2,3}/` 3 process repeats at 20 warmup/120 frames for all 36 scenarios across 1920×1080, 2560×1440, 3840×2160, `noise_summary.json`, `hardware/pixels/`, `warp/pixels/`, `hw_vs_warp_pixel_comparison.json`). E0 cross-repeat pixels `36/36` identical; subsequent experiments also built paired 3-repeat same-driver baselines with `noise_summary.json` (E2, E6, E7 bi0). |
| **G2** Every E1–E7 experiment has isolated before/after result including affected-pass and total timing, CPU impact where relevant, and explicit accept/revert based on gain exceeding measured noise | **PASS** | Ledger and raw A/B JSONs retained under `build/optimization-ab/experiments/e1..e7/` and tabulated in `PROGRESS_LOG.md`. Accepted: E1 (Soft total GPU mean `+9.4032%`, `t` strong), E2 (HBlur `+43.45%` / VBlur `+43.40%` mean, Soft total `+12.9989%` with `gain/SE` min `>17`), E6 (moving-camera `Render` CPU mean gain `99.38–99.60%`, block ranges non-overlapping), E7 (zero-bloom total GPU mean `+29.13%`, `18/18` gains exceed baseline 3-run spread). Rejected and reverted: E3 (StarSplat mean `+0.036%`, neutral), E4 (StarSplat mean `-0.46%` plus slower upload), E5 (StarSplat mean `-1.40%`, total GPU `-0.89%`). |
| **G3** Accepted changes preserve intended image: bit-identical where practical, numerical differences quantified on WARP/hardware, retained image sets pass visual inspection without meaningful degradation | **PASS** | Classic pixels `18/18` bit-identical at every step and `18/18` bit-identical from E0 to current on both AMD and WARP (fresh cumulative compare in `build/optimization-ab/audit/pixel_comparison_*_summary.json`). Nonzero Soft cumulative vs E0 quantified directly on AMD/WARP: max byte diff `3/255`, worst mean `0.000244` (AMD) / `0.000251` (WARP) byte, worst RMS `0.01584` / `0.01609` byte. E1/E2 intermediate-fold differences were quantified per step (`2/255` max each) and visually inspected; E6 default-0 and E7 standard pixels `36/36` bit-identical to prior; E7 zero-bloom pixels `18/18` bit-identical AMD & WARP and `0.0` diff vs Classic star-only. Current and packaged 1440p images re-inspected via `ReadMediaFile` in this audit (clean starfields and bloom, no artifacts). |
| **G4** Full Debug/Release builds and CTest pass; renderer state, native lifetime, zero steady allocation, catalog/export/session/dialog behavior, and external consumer remain valid | **PASS** | Fresh main `build/windows-msvc` builds: Debug `rc=0` (`18.13s`), Release `rc=0` (`24.19s`). Full CTest via presets: Debug **`38/38` PASS** (`rc=0`, wall `204.61s`, CTest `204.58s`), Release **`38/38` PASS** (`rc=0`, wall `91.35s`, CTest `91.32s`) — includes native safety/lifetime/zero-allocation, state restoration, benchmark runner, export/cubemap, generator view/smoke, and Python audit suites. Extracted-package external `find_package` consumer built and ran with exact expected output. Repo `test_doc_audit.py` `9/9` OK. |
| **G5** Rejected candidates are reverted, accepted changes and measurement semantics are documented, no unreviewed visual-tradeoff candidate is silently accepted, and final source is committed/pushed | **PASS** | Rejected E3/E4/E5 code absent from `e4eb31c` (log commits `3a16b80`/`fb426a4`/`68c468b` touched only `PROGRESS_LOG.md`; direct source checks verified unrotated upload, CB catalog rotation, `ApparentMagnitude` + shader `pow`, original `StarSplatConstants` CB layout). Accepted E1/E2/E6/E7 documented in `CHANGELOG.md`, `README.md`, `docs/INTEGRATION.md`, `docs/PERFORMANCE.md`, `docs/GENERATOR.md`, and headers. All production source is committed and pushed at `e4eb31c` (`HEAD == origin/main`). Only the audit deliverables (`PROGRESS_LOG.md` append and new `AUDIT_REPORT.md`) are left uncommitted per the explicit audit instruction "Do not commit/push". |

**Session-level verdict (frozen taxonomy): `CONTINUE`** — all five gates `PASS`; session may close (archive/lifecycle and commit of audit report files belong to the parent workflow).

## 1. Cumulative Diff Review (`79a0069..e4eb31c`)

- Diff scope: **37 files changed, `+3,823` / `-316` lines** (full name-status list in `build/optimization-ab/audit/code_and_layout_review.json`). Production-facing areas:
  - `cmake/shaders.cmake`, `shaders/Upscale.hlsl` (deleted), `shaders/ShaderLayout.hlsli`, `shaders/SoftComposite.hlsl` (already folded in working tree/E1), `shaders/BlurX.hlsl`, `shaders/BlurY.hlsl`, `src/Infrastructure/Rendering/D3D11/D3D11GpuTimer.{h,cpp}`, `D3D11Renderer.cpp`, `include/TheStars/D3D11/D3D11Renderer.h`, `include/TheStars/Core/RenderStatistics.h`, `src/Application/Performance/BenchmarkRunner.cpp`, `src/Composition.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp`, `tools/benchmark/{main.cpp,benchmark_io.cpp,benchmark_capture.*}` (E0 custom/capture controls), `tools/benchmark_pixels.py` (new pixel pack/compare/noise tool), tests, and docs (`README.md`, `CHANGELOG.md` — committed E1/E2/E6/E7 bullets verified present, `docs/*`).
  - Zero remaining source/build references to `UpscalePS`, `SoftFullBloom`, `kUpscalePixel`, or `Upscale.hlsl` (`grep` check empty; only intentional `RenderPass::Upscale` enum source-compatibility references and UI string ID `performance.upscale` which is skipped while invalid).

### Single-Responsibility and Layering

- **Core** (`RenderStatistics.h`, `RenderSettings.h`, `RenderPass` enum): pure C++ domain types (`<array>`, `<cstddef>`, `<cstdint>` only in `RenderStatistics.h`), no Windows/D3D11 dependencies. `RenderPass::Upscale = 4` retained at value 4 for source compatibility; `VisibleCountValid` added as defaulted field alongside `CountsValid` without removing fields.
- **Infrastructure D3D11** (`D3D11Renderer`, `D3D11GpuTimer`): owns GPU passes, active pass mask computation (`ActiveMaskForMode(BloomMode, bool softZeroBloom)`), timestamp bracketing, and count projection/caching. Visible-count policy uses `std::chrono::steady_clock` with zero heap allocation in `Render` (tested in both `D3D11RendererTests` and `D3D11NativeSafetyTests`).
- **Application** (`BenchmarkRunner`): depends on interfaces (`IRenderStatisticsSource`, `IClock`) and Core types only; derives pass expectations from `scenario.Bloom` and `scenario.Settings.BloomIntensity` and dedups published GPU cohorts by `GpuTimingsFrameSequence`.
- **CLI / composition wiring**: benchmark options parsing and custom-only validation isolated in `tools/benchmark/main.cpp`; generator `250 ms` visible-count policy and UI row condition wired in `Composition.cpp` and `ImGuiGeneratorView.cpp`, with UI strings still in `UiStrings.cpp` (no new string IDs).

### CPU / HLSL Layout Consistency (Programmatic Cross-Check)

Verified C++ declaration-order offsets/`static_assert` sizes against HLSL `packoffset` / field offsets in `ShaderLayout.hlsli` (saved in `code_and_layout_review.json`):

| Struct | Size | C++ / HLSL offsets (bytes) | Result |
|---|---:|---|---|
| `GpuStarData` / `StarData` | 48 B | `SourceId` 0, `DistancePc` 4, `SpectralType` 8, `Flags` 12, `Direction` 16, `ApparentMagnitude` 28, `Color` 32, `TemperatureK` 44 | **MATCH** |
| `StarSplatConstantsData` / `StarSplatConstants` | 96 B (16-byte aligned) | `CameraRight` 0 (`c0.x`), `CameraUp` 16 (`c1.x`), `CameraForward` 32 (`c2.x`), `VerticalFovRadians` 48 (`c3.x`), `AspectRatio` 52 (`c3.y`), `TargetSize` 56 (`c3.z`), `Exposure` 64 (`c4.x`), `StarSizeMode` 68 (`c4.y`), `AngularSigmaArcmin` 72 (`c4.z`), `LegacyPixelSigma` 76 (`c4.w`), `RotationX/Y/Z` (`CatalogRotationDegrees` float3) 80/84/88 (`c5.x`), `CatalogCount` 92 (`c5.w`) | **MATCH** (C++ consecutive floats `RotationX` asserted 80 and `CatalogCount` asserted 92; `RotationY/Z` computed sequentially 84/88) |
| `ClassicCompositeConstantsData` (shared composite layout) | 48 B | `ScreenSize` 0, `InvScreenSize` 8, `BloomThreshold` 16, `BloomIntensity` 20, `ExtinctionPreview` 24, `DimmingPreview` 28, `EnableTonemapping` 32, `OutputSrgb` 36 | **MATCH** |
| `SoftPrefilterConstantsData` / `SoftPrefilterConstants` | 48 B | `SourceSize` 0, `InvSourceSize` 8, `BloomThreshold` 16, `BloomKnee` 20, `OutputSize` 24, `InvOutputSize` 32 | **MATCH** |

Shaders compiled through fxc during builds with warning-free flags (`fxc` found at Windows SDK `10.0.26100.0` during configure).

### Pass Masks and Source-Frame Validity

- Active masks: Classic = `StarSplat + Composite` (`0x21`); SoftHdr `BloomIntensity > 0` = `StarSplat + BloomPrefilter + HorizontalBlur + VerticalBlur + Composite` (`0x2F`); SoftHdr `BloomIntensity == 0` = `StarSplat + Composite` (`0x21`). `RenderPass::Upscale` (bit 4) is **never** in any active mask.
- `D3D11GpuTimer` stores `slot.ActivePassMask` per slot/cohort, issues pass timestamps only for bits in that mask, computes `RequiredMaskForActiveMask` from it, and publishes only complete non-disjoint cohorts (`slot.SubmissionIndex` newest valid). Published `PassGpuTimeValid_[p]` and `PassGpuTimeMs_[p]` use that same `bestMask` (`false`/`0.0` for inactive), and `GpuTimingsFrameSequence_ = bestFrameSeq` (`slot.FrameSequence`, the issuing `Render` frame's sequence). Dynamic transitions between 0 and >0 bloom therefore never mix pass sets across cohorts (tested in `D3D11GpuTimerTests`).
- `BenchmarkRunner` collects pass samples only inside accepted unique GPU total cohorts where `PassGpuTimeValid[p]` is true, computes `ExpectedActive` with intensity, requires `Valid = ExpectedActive && count == GpuTotalMs.Count` and zero sample counts for inactive passes for `Complete`, and checks `VisibleCountValid` before recording scenario counts. Reports include self-describing `passSampleDefinition`.

### Rotation, Flux, Exposure, and Zero-Bloom Correctness

- **Rotation**: `SetCatalog` uploads unrotated `star.Direction` (`dst.Direction[0..2] = star.Direction...`, `RotateDirection` absent from `SetCatalog` body) and stores `Impl_->CatalogRotation = candidateRotation`; `Render` uploads `RotationX/Y/Z` from `CatalogRotation` and `StarSplat.vert.hlsl` applies `RotateCatalogDirection(star.Direction, CatalogRotationDegrees)` (X then Y then Z). CPU visible-count loop uses `RotateDirection(star.Direction, Impl_->CatalogRotation)` and `ProjectStar` on the same camera basis, so CPU count and GPU draw match.
- **Flux / exposure**: per-vertex flux remains `pow(10.0f, -0.4f * star.ApparentMagnitude)` in shader (`dst.ApparentMagnitude` uploaded, no `Flux` field), exposure applied once in `StarSplat` (`exp2(Exposure)`) with no extra `*2`/exposure multiply in `SoftComposite` (comment and code verified).
- **Zero-bloom Soft fast path**: at `SoftHdr` and `BloomIntensity == 0.0F`, prefilter/X-blur/Y-blur CB maps, draws, and pass brackets are skipped while `SoftComposite` still applies `ExtinctionPreview`, `DimmingPreview`, ACES tonemapping, and sRGB transform with CB `BloomIntensity = 0.0`. Binding `HdrTarget` SRV at `t1` ensures `BloomTexture * 0.0f` is finite exact `+0.0` with no dependence on stale/unwritten `SoftTempTarget`. Verified bit-identical before/after on AMD & WARP (`18/18` each) and max float diff `0.0` vs Classic star-only both Off/Linear and ACES/sRGB+preview factors.

### Visible-Count Stale Semantics (E6 Review)

- Default `intervalMs = 0` (benchmark and external `D3D11Renderer` default) preserves every-change behavior and `VisibleCountValid = true` after every successful `Render`.
- With `intervalMs > 0`, camera-only changes inside the window reuse `CachedVisibleCount`, set `VisibleCountValid = false`, keep `LastCountCamera` at the last computed pose (so elapsed-time checks and change detection remain correct until refresh), and leave `CountsValid = true` and `CatalogStarCount` untouched. First/discrete changes (`SetCatalog`, `ResizeTarget` including same-size, `RenderSettings` change), `ResetStatistics()`, policy value changes, camera return to last counted pose, and interval expiry all yield a valid fresh/exact count.
- Generator selects `250.0` ms in `Composition.cpp`; Performance `Visible Stars` row is drawn only when `stats.CountsValid && stats.VisibleCountValid` (never displays a stale count or fabricated `0`). `RenderCubemapFace` suppresses internal visible-count work and restores cache/timer/`Statistics` via guards (bit-identical statistics and pixels verified in unit tests).

### Absence of Reverted Code (E3 / E4 / E5)

- Git evidence: commits `3a16b80` (E3 log), `fb426a4` (E4 log), and `68c468b` (E5 log) each touch **only** `.flybywire/active/2026-12-26_Feature_RenderingOptimizationAB/PROGRESS_LOG.md` (`git show --name-only` verified). No candidate commit exists for E3/E4/E5 between `ba7002b` and `c5de62f` except these log commits.
- Source checks at `e4eb31c` all `True` (saved in `code_and_layout_review.json`): no `TanHalfFovY`/`SigmaPixels`/`ExposureScale` CB fields from E3 and `ComputeSigmaPixels()` retained in vertex shader; no CPU `RotateDirection` in `SetCatalog` and CB catalog rotation applied in vertex shader from E4 baseline; `ApparentMagnitude` field at offset 28 and shader `pow(10.0f, -0.4f * star.ApparentMagnitude)` with no `Flux` field from E5. (Note: E6 added `SoftComposite`/visible-count changes and E7 added zero-bloom changes — neither overlaps the reverted E3/E4/E5 code.)

## 2. Main Build and Full CTest Results (`build/windows-msvc`)

- Original `CMakeCache.txt` backed up before configure (bytes and `mtime_ns`); `_deps` cached sources used offline with `-DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` on `cmake --preset windows-msvc` so no network fetch/update occurred.
- After tests, `CMakeCache.txt` was restored to exact original bytes and original `mtime_ns` (`cacheRestoredExact = True`; re-verified `True` after package install). `_deps` git HEADs verified exact: `imgui-src` `1ddd7ee13d12cf2663ca175141e38398fab39711`, `nlohmann_json-src` `55f93686c01528224f448c19128836e7df245f72`.
- Raw commands/results (full logs in `build/optimization-ab/audit/main_ctest_{Debug,Release}.log` and summary in `main_build_and_ctest.json`):

| Step | Command | rc | Wall (s) | Result |
|---|---|---:|---:|---|
| Configure offline | `cmake --preset windows-msvc -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` | 0 | 0.99 | Configured fxc SDK `10.0.26100.0`; build files generated in `build/windows-msvc` |
| Build Debug | `cmake --build --preset windows-msvc-debug --parallel` | 0 | 18.13 | Built generator, benchmark, test executables |
| Build Release | `cmake --build --preset windows-msvc-release --parallel` | 0 | 24.19 | Built generator, benchmark, test executables |
| Full CTest Debug | `ctest --preset windows-msvc-debug` | 0 | 204.61 | `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) = 204.58 sec` |
| Full CTest Release | `ctest --preset windows-msvc-release` | 0 | 91.35 | `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) =  91.32 sec` |
| Bootstrap version | `build/windows-msvc/Debug/TheStarsGenerator.exe --version` (isolated APPDATA) | 0 | — | Exact `'TheStars Generator 0.1.0\n'` |
| Doc audit | `python -B tests/Python.Tests/test_doc_audit.py` | 0 | — | `Ran 9 tests ... OK` (9/9) |

`build/c28-real-export` outputs touched by CTest were restored from pre-audit byte/mtime copies and verified against the protected manifest (`0` mismatches).

## 3. Package Rebuild and Separate Package Verification

Packages were rebuilt with `tools/build_release_package.py` into a **new retained directory** `build/optimization-ab/final-packages/` so historical `build/release/` (including historical `TheStarsGenerator-0.1.0-win-x64-acceptance.json`) was not overwritten. At package build time `git status --short` was completely empty (clean `e4eb31c` tree).

Build command: `python -B tools/build_release_package.py --repo-root <repo> --build-dir <repo>/build/windows-msvc --cmake <cmake.exe> --out-dir <repo>/build/optimization-ab/final-packages` (`rc=0`, wall `5.94s`; package script's built-in checks passed: `check_source_pins`, 21 public headers, `TheStars::Infrastructure` absent from exported targets, staged README == `PackageREADME.md`, asset file list & byte equality, staged forbidden checks). Builder's `thestars_c41_stage_*` temp staging dirs were cleaned (`0` leftovers). Sidecar `.sha256` files and `SHA256SUMS.txt` written in `final-packages/` were re-verified against recomputed SHA-256 of the files.

| Artifact | New SHA-256 | New size (bytes) | Members | Historical zip SHA-256 (in `build/release/`, unchanged) |
|---|---|---:|---:|---|
| `TheStarsGenerator-0.1.0-win-x64.zip` | `e0ef51f3c2a19ab1235cb30aed1f47747f363a5a0d375b7c6945cc7c7a64abac` | `63,121,400` | 69 | `0570c9b08f4f0181573d013abaee214c0018cdc680ce3c84d81d3121200c4899` (`63,087,987` B) — new != historical (`True`) |
| `TheStars-0.1.0-source.zip` | `3ce84126f45d8db6902f59875cd5df788a79819f8b647dde455f23db9b1bdc54` | `61,896,268` | 343 | `2ea63e8bb8a2c1554add89bc9d0595a059120b14646285953bc6cf014b321591` (`61,326,491` B) — new != historical (`True`) |

Historical `build/release/` files were verified to still match its own historical `SHA256SUMS.txt` (`True`). New package verification is recorded **separately** in `build/optimization-ab/audit/package_build_result.json`, `package_verification.json`, and `package_runtime_results.json` — historical acceptance JSON was neither edited nor relied upon as new evidence.

Separate verification performed on extracted archives (into temporary scratch later deleted with `work/`):

| Check | Raw result |
|---|---|
| Zip path safety & member counts | 0 absolute/`..` paths; binary 69 file members, source 343 file members |
| Forbidden-file checks (builder `find_forbidden` + active-session checks) | Binary: 0 violations, 0 `GATES.md`/`PROGRESS_LOG.md`/`AUDIT_REPORT.md`/`CMakeCache.txt` hits; source: 0 violations, **0 `.flybywire/active/` members**; `0` forbidden files on extracted trees **after** running exes and Python tools (`PYTHONDONTWRITEBYTECODE=1`) |
| Source provenance vs `e4eb31c` blobs | All **343/343** members content-identical to HEAD blobs after CRLF normalization; 342 byte-identical raw, 1 file (`src/Infrastructure/Generator/ImGuiDx11Backend.cpp`, pre-existing CRLF checkout file) differed only by CRLF working-tree vs LF git-blob line endings (0 content differences; `git status` clean) |
| Extracted `TheStarsGenerator --version` | `rc=0`, stdout `'TheStars Generator 0.1.0\n'`, stderr `''` |
| Extracted `TheStarsGenerator --smoke` (isolated smoke env) | `rc=0`, exact expected stdout `'smoke frames=5 ... sessionVerified=1\n'`, stderr `''`, uses extracted package `RealSky.bin` (`True`), preview BMP size `5,760,054` B, `rendererRestoredBitExact=1`, `rotationFrameUploadsAdded=0` |
| Extracted `TheStarsBenchmark --smoke --driver hardware` | `rc=0`, `complete=True`, `mode="smoke"`, `referenceGrade=False`, `16/16` scenarios completed, stderr `''` |
| Extracted `TheStarsBenchmark --custom` (1080p & 1440p, Classic & Soft, Legacy & Angular) | `rc=0`, `mode="custom"`, `referenceGrade=False`, `complete=True`, 8/8 scenarios, `passGpu` `expectedActive`/`valid` and sample counts all consistent (active sample count 8, inactive 0) |
| Extracted `TheStarsBenchmark --custom --bloom-intensity 0` (E7 flag in package) | `rc=0`, `referenceGrade=False`, `complete=True`, 2 scenarios all `bloomIntensity=0.0`, StarSplat & Composite valid and bloom passes + Upscale `expectedActive=false` with `sampleCount=0` |
| Packaged `tools/benchmark_pixels.py pack` and `tools/validate_catalog.py` | `pack` `rc=0` (`Packed 8 pixel scenarios ...`); `validate_catalog.py` `rc=0` on packaged `RealSky.bin` (`109,400` stars) |
| External `find_package` consumer from **packaged** `docs/INTEGRATION.md` §2 snippets (`CMAKE_PREFIX_PATH=<extracted pkg>`) | Configure `rc=0`, build `rc=0`, run `rc=0`; exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''` |
| Docs relative links & anchors (same helper logic as `test_doc_audit.py`) | Binary package: 10 md files, 107 links/anchors checked, **0 errors, 0 plain `http://` links**. Source package: 90 md files, 148 links/anchors checked, **0 errors, 0 plain `http://` links** |
| Licenses & notices (both packages) | `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md` present and **byte-identical** to repo root in both; `CC BY-SA 4.0` and `NonCommercial` notices present; both dependency pins present in notices |
| Isolation during package runs | Isolated non-smoke APPDATA entries created = `0`; isolated clean CWD files = `0`; real APPDATA verified unchanged afterwards |
| Package verification overall | **`PASS`** (`package_verification.json` `packageVerificationVerdict: "PASS"`) |

## 4. Ledger Confirmation and Cumulative Accepted Performance (Without Mixing Baseline Scopes)

### Confirmed Experiment Ledger

| ID | Scope | Baseline scope used in A/B | Verdict / commit | Key measured result |
|---|---|---|---|---|
| E0 | Baseline + 36-scenario custom benchmark & pixel tools | Pre-program baseline | Done (`700c0bd`) | 3 AMD repeats at 1080p/1440p/4K recorded; cross-repeat pixels `36/36` identical |
| E1 | Fold half-res bloom upscale into `SoftComposite` | E0 baseline | **ACCEPT** (`711f794`) | Soft total GPU mean `+9.4032%`; Classic pixels bit-identical; SoftHdr max `2/255` diff visually verified |
| E2 | Paired bilinear Gaussian blur taps (`17` fetches vs `31`) | E1 candidate runtime | **ACCEPT** (`ba7002b`) | HBlur `+43.4487%` / VBlur `+43.4012%` mean; Soft total GPU `+12.9989%` mean (1440p `+12.7526%`) |
| E3 | Precompute frame uniforms into CB | E2 runtime (`ba7002b`) | **REVERT** (log-only `3a16b80`) | StarSplat mean gain `+0.036%` (neutral); reverted before any source commit |
| E4 | Upload-time rotation | E2 runtime | **REVERT** (log-only `fb426a4`) | StarSplat mean `-0.46%` (neutral) and upload cost increase; reverted |
| E5 | Upload-time magnitude-to-flux | E2 runtime | **REVERT** (log-only `68c468b`) | StarSplat mean `-1.40%`, total GPU `-0.89%` (neutral/worse); reverted |
| E6 | Rate-limited visible count (`0` default, `250 ms` generator) | Same-code interleaved `0` vs `250 ms` policy (moving camera); E2 static baseline (static GPU) | **ACCEPT** (`c5de62f`) | Moving-camera `Render` CPU mean gain `99.38%` / `99.60%` / `99.55%`; static GPU unchanged within noise |
| E7 | Zero-intensity Soft bloom fast path | CLI-only pre-E7 build on E1/E2/E6 runtime (5 active passes at `0` intensity confirmed) | **ACCEPT** (`e4eb31c`) | Zero-bloom total GPU mean `+29.1291%` incremental; output bit-identical |

### Scope A — Default-Matrix Static SoftHdr GPU Cumulative Gain (E0 → E1 → E2, unchanged by E6/E7)

Scope: standard 36-scenario default matrix (`SoftHdr` intensity `0.5` for 18 Soft scenarios; `Classic` for 18 Classic scenarios), 20 warmup / 120 measured frames. E6 leaves default `0` policy code path and static GPU timings unchanged; E7 touches only `BloomIntensity == 0`. Chain continuity verified exact from retained JSONs and reports:

- `max |E1.varMean - E2.baseMean| = 0.0 ms` (E2's baseline runs ARE E1's retained candidate runs)
- `max |mean(E0 retained repeat_1..3 reports) - E1.baseMean| = 0.0 ms`
- `max |mean(E2 retained repeat_1..3 reports) - E2.varMean| = 0.0 ms`

| Resolution (6 Soft scenarios each) | Group mean GPU ms E0 -> E1 -> E2 | Reduction from group mean ms (ratio of means) | Mean of per-scenario cumulative gains (per-scenario min..max) |
|---|---|---:|---|
| 1920×1080 | `0.515087` -> `0.484978` -> `0.453367` | `+11.98%` (`11.9824%`) | **`+15.23%`** (`15.2332%`, range `8.92%`–`26.86%`) |
| 2560×1440 | `0.626248` -> `0.577515` -> `0.516132` | `+17.58%` (`17.5836%`) | **`+20.46%`** (`20.4621%`, range `13.20%`–`32.75%`) |
| 3840×2160 (4K) | `0.934865` -> `0.834723` -> `0.696050` | `+25.55%` (`25.5454%`) | **`+27.09%`** (`27.0901%`, range `21.13%`–`36.82%`) |
| **All 18 Soft** | **`0.692067` -> `0.632405` -> `0.555183`** | **`+19.78%`** (`19.779%`) | **`+20.93%`** (`20.9285%`, range `8.92%`–`36.82%`) |

Notes on statistics: per-scenario cumulative gain is `(mE0 - mE2)/mE0`, identically equal to compounding time-remaining ratios `1 - (1 - g1)(1 - g2)` (`max` identity residual `0.0` in `cumulative_performance.json`). Mean of per-scenario percentages weights scenarios equally; ratio of group mean GPU times weights by baseline pass duration — both are reported explicitly rather than conflated. Step E1 reported Soft mean gain `+9.4032%` and E2 reported step mean gain `+12.9989%` (those are each step's mean of per-scenario percentages against its own immediate baseline). E6 static GPU check: StarSplat mean `+0.10%`, total GPU mean `-0.24%` (within noise). Classic control cumulative gain mean `+0.50%` median `+0.003%` (Classic pipeline code unchanged; Classic pixels bit-identical to E0).

### Cumulative Pixel Check vs E0 (Fresh Audit Compare)

Fresh `benchmark_pixels.py compare` of retained E0 baseline pixels vs current default-matrix E7 pixels (which are bit-identical to E2/E6 standard pixels):

- AMD and WARP: **Classic `18/18` bit-identical** on both drivers.
- SoftHdr cumulative vs E0: `0/18` bit-identical (expected intermediate-fold and paired-bilinear sampling changes); AMD worst max byte diff `3/255`, worst mean `0.00024386` byte, worst RMS `0.01584` byte; WARP worst max `3/255`, worst mean `0.00025141` byte, worst RMS `0.01609` byte. Small bounded pixel differences, quantified on both hardware and WARP.

### Scope B — E6 Moving-Camera CPU `Render` Time (Separate Metric Domain; Not Multiplied With GPU Pass Gains)

Measured on the E6 candidate in interleaved `0 ms` vs `250 ms` policy blocks on the same code (3 process runs × 2 block pairs per catalog = 6 blocks/policy/catalog at 1440p, 2-in-flight query sync outside `Render` timer; means include the 250 ms refresh spikes):

| Catalog | `Render` CPU mean ms (`0` -> `250` ms) | Mean `Render` CPU gain | Median `Render` CPU gain | Visible-count updates/s (`0` -> `250` ms) |
|---|---|---:|---:|---|
| `proc50k` | `2.1224` -> `0.0132` | `+99.376%` | `+99.570%` | `340.38` -> `3.75` Hz |
| `bundled400k` | `16.8141` -> `0.0667` | `+99.603%` | `+99.945%` | `53.37` -> `3.61` Hz |
| `proc500k` | `21.2299` -> `0.0955` | `+99.550%` | `+99.956%` | `42.55` -> `3.75` Hz |

### Scope C — E7 Zero-Intensity Soft Incremental Gain (Applies Only to `BloomIntensity == 0`)

Measured on E7 against a pre-E7 runtime that already included E1/E2/E6 (18 zero-bloom Soft scenarios at 1080p/1440p/4K, 20/120 frames, 3 AMD process repeats):

- Total GPU gain vs pre-E7 zero-bloom path: mean **`+29.1291%`** (median `+26.12%`, min `+11.297%`, max `+58.59%`); all 18 scenarios exceed baseline 3-run spread.
- By resolution mean total GPU gain: **1080p `+21.41%`**, **1440p `+27.73%`**, **4K `+38.25%`**. CPU submit mean gain `+18.64%`, frame interval mean gain `+27.04%`.
- **Scope boundary**: E0 baseline did not run intensity-0 scenarios (no `--bloom-intensity` control existed), so a full E0→E7 zero-bloom ratio is **not directly measured** and is not estimated by multiplying Scope A and Scope C percentages. E7 is reported as the measured incremental gain over the pre-E7 zero-bloom path.

## 5. Visual and Live Performance Tab Verification

- Representative 1440p images inspected via `ReadMediaFile` during audit:
  - Current retained default-matrix `build/optimization-ab/experiments/e7/variant_standard/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B): clean Soft HDR starfield with soft bloom, visually indistinguishable from baseline bloom structure.
  - Extracted packaged binary benchmark custom 1440p output (`2560x1440_proc50k_softhdr_legacy.png`, `78,911` B, packed by packaged `benchmark_pixels.py` and inspected before temporary scratch cleanup): clean star points and bloom on black, no artifacts.
- Live Performance tab: `GeneratorViewTests` exercises the Performance tab with valid (`CountsValid && VisibleCountValid`) and stale (`VisibleCountValid=false`) and invalid (`CountsValid=false`) statistics, and `Generator.ShellSmoke` (`uiVerified=1`) and package smoke pass. An interactive desktop UI screenshot was not taken to avoid touching real APPDATA or user session/window state; Performance tab stale-row hiding logic was verified by code inspection and tests.

## 6. Preservation, Cache Restoration, and Cleanup

- `build/optimization-ab/work/` (including isolated `work/build` tree, all audit scripts, temporary manifests, C28/cache backups, extracted packages, consumer builds, smoke outputs, and benchmark scratch) was **deleted entirely** after verification results were saved into `build/optimization-ab/audit/`.
- Protected manifest check: **`1,610`** protected files (all prior `baseline/`, `experiments/` E1–E7 evidence, `build/release/` historical packages & acceptance JSON, `build/benchmarks`, `build/c28-real-export`, other prior `build/` artifact dirs, and `GATES.md`) verified with **`0` SHA-256/size/`mtime_ns` mismatches** (`preservation_summary.json`).
- Real APPDATA: `session.json` and `settings.json` sha256/size/`mtime_ns` exact, directory listing unchanged (`['session.json', 'settings.json']`), `C:\Users\Matt\Documents\TheStars` absent. `__pycache__` directories in repo = **`0`** (checked repo-wide after cleanup).
- `build/optimization-ab/` children now: `['audit', 'baseline', 'experiments', 'final-packages']`. Main `build/windows-msvc` retains the freshly built Debug/Release runtimes and restored original `CMakeCache.txt`.

## 7. Residual Concerns and Non-Blocking Notes

1. **Audit deliverables uncommitted by instruction**: production source is already committed and pushed at `e4eb31c` (`origin/main`), while `PROGRESS_LOG.md` (modified) and `AUDIT_REPORT.md` (new) are left uncommitted in the working tree per the explicit "Do not commit/push" instruction. Parent workflow should commit/archive session artifacts as desired and update master index per lifecycle.
2. **Minor comment-only imprecision (not fixed per no-production-change rule)**: `include/TheStars/D3D11/D3D11Renderer.h` `GetStatistics` doc comment says `SoftHdr marks folded Upscale pass invalid/0.0 (other 5 passes valid)`. That phrasing applies to nonzero SoftHdr; with E7 `BloomIntensity == 0` only 2 passes (`StarSplat`, `Composite`) are valid. The behavior itself is correct and the 2-pass rule is accurately stated in the `Render` comment directly above in the same header, `CHANGELOG.md`, `docs/PERFORMANCE.md`, and `docs/INTEGRATION.md`, and enforced by tests. Low-priority follow-up polish if editing docs later; not a blocker.
3. **Pass-row doc captions**: `docs/images/performance-view.png` is a pre-E1 capture showing 6 Soft pass rows; both `GENERATOR.md` and `VALIDATION.md` explicitly label it historical/pre-fold. `GENERATOR.md` correctly states each pass row is drawn only when `stats.PassGpuTimeValid[i]` is true (so at zero-bloom intensity 0 only the StarSplat and Composite pass rows are drawn; its `SoftHdr 5 passes active` sentence applies to `BloomIntensity > 0`). Historical image captions were not altered during the audit.
4. **Measurement semantics to keep distinct in downstream summaries**: cumulative default Soft GPU improvement (~`+20.93%` mean of per-scenario ratios / `+19.78%` ratio of mean times vs E0) must not be conflated with E6 moving-camera CPU `Render` percentages or E7 zero-bloom incremental percentages. Offscreen benchmark frame intervals are non-present offscreen cadence, not vsync display FPS (documented in `PERFORMANCE.md`).

## 8. Final Paths

- **Audit report**: `.flybywire/active/2026-12-26_Feature_RenderingOptimizationAB/AUDIT_REPORT.md`
- **Session log**: `.flybywire/active/2026-12-26_Feature_RenderingOptimizationAB/PROGRESS_LOG.md`
- **Retained audit evidence JSON/logs**: `build/optimization-ab/audit/` (`code_and_layout_review.json`, `main_build_and_ctest.json`, `main_ctest_Debug.log`, `main_ctest_Release.log`, `package_build_result.json`, `package_verification.json`, `package_runtime_results.json`, `cumulative_performance.json`, `cumulative_pixel_comparison_summary.json`, `pixel_comparison_amd_e0_vs_current_std.json`, `pixel_comparison_warp_e0_vs_current_std.json`, `preservation_summary.json`)
- **Final rebuilt packages** (with `.sha256` sidecars and `SHA256SUMS.txt`):
  - Binary: `build/optimization-ab/final-packages/TheStarsGenerator-0.1.0-win-x64.zip` (`e0ef51f3c2a19ab1235cb30aed1f47747f363a5a0d375b7c6945cc7c7a64abac`)
  - Source: `build/optimization-ab/final-packages/TheStars-0.1.0-source.zip` (`3ce84126f45d8db6902f59875cd5df788a79819f8b647dde455f23db9b1bdc54`)
- **Main built runtimes** (from fresh `build/windows-msvc` builds):
  - Generator: `build/windows-msvc/Debug/TheStarsGenerator.exe` and `build/windows-msvc/Release/TheStarsGenerator.exe`
  - Benchmark: `build/windows-msvc/Debug/TheStarsBenchmark.exe` and `build/windows-msvc/Release/TheStarsBenchmark.exe`
  - Generator CLI: `build/windows-msvc/Debug/TheStarsGenerate.exe` and `build/windows-msvc/Release/TheStarsGenerate.exe`
