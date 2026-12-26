# Audit Report: Star Splat Optimization A/B Program — Phase 3 Final Audit

## Date: 2026-12-26
## Type: Feature Program Final Audit (Phase 3)
## Baseline and HEAD Audited

- Cumulative diff baseline: `1993eaf` (`1993eafb5f930ba3b36c513d7a7cae8932992e40`, prior Rendering Optimization A/B audit commit).
- Audited HEAD: `9ae9f41` (`9ae9f41c56a2c67c73cdb8d1bffa4e6c8b9e1a6d`, `test(performance): record visibility compaction result`). `origin/main` is also `9ae9f41` (`HEAD == origin/main`).
- Accepted experiments: **S1 only** (`a44a1ec`, four-vertex triangle strip). Reverted experiments: **S2** (log-only `9a37e33`), **S3** (log-only `40b056b`), **S4** (log-only `9ae9f41`). Preceding E1/E2/E6/E7 optimizations are retained unchanged from baseline `1993eaf`.
- Blocking defects found: **0**. Production source files were **not modified** during this audit. No commits and no pushes were performed. Frozen `GATES.md` was **not modified**.

## Frozen Gates Re-verification

- `GATES.md` SHA-256 is `a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456` — identical to the value frozen at program start (`2026-12-26T07:49:05-05:00`) and verified byte/size/`mtime_ns` unchanged after the audit (`gatesEntryExactUnchanged=True`).
- Its internal table rows and Session Verdict still read `PENDING` because the freeze rule and this audit's explicit instruction forbid editing `GATES.md`; verdicts are recorded here and in `PROGRESS_LOG.md`.
- Gate criteria were never altered, narrowed, or relaxed -> none are `INVALID`.

### Gate Verdicts (Frozen Taxonomy: PASS / FAIL / INVALID)

| Gate | Verdict | Raw evidence and basis |
|---|---|---|
| **G1** Current optimized baseline characterized with retained same-driver timings and reference pixels before each candidate | **PASS** | S1 captured fresh pre-S1 `1993eaf` AMD 3-repeat (20 warmup / 120 frames) timings + `noise_summary.json` and AMD/WARP reference pixels in `build/star-splat-ab/experiments/s1/baseline/` (cross-repeat raw equality `36/36`, fresh baseline pixels `36/36` equal to retained E7 pixels on AMD & WARP). Every subsequent experiment (S2, S3, S4) likewise captured its own fresh pre-candidate S1 baseline before source edits (retained `experiments/s2/baseline/`, `s3/baseline/`, `s4/baseline/` with 3 AMD repeats, WARP runs, pixel bundles, noise summaries; S4 fresh baseline also `36/36` bit-identical to S1 `variant` on AMD and WARP). |
| **G2** S1–S3 isolated timing, pixel, visual, and regression results with explicit accept/revert beyond noise | **PASS** | S1 **ACCEPT** (`a44a1ec`): StarSplat mean `+35.69%` / median `+33.18%` (`+32.34%` to `+45.34%`), total GPU mean `+19.12%`; pixels `36/36` bit-identical on AMD and WARP; candidate CTest pass. S2 **REVERT** (log `9a37e33`): VS slots `172 -> 85` but interleaved StarSplat mean `+0.16%` / median `+0.04%` and total GPU `+0.04%` (neutral within noise). S3 **REVERT** (log `40b056b`): 28B stride verified in fxc asm/`GetDesc` and pixels `36/36` bit-identical, but StarSplat mean `-2.93%` / median `-0.08%`, total GPU `+0.04%`, upload reductions (`2.79%`/`1.12%`/`1.37%`) within paired noise (`t` `1.078–1.197`). S1–S3 raw A/B JSONs and pixel bundles retained in `experiments/s1`–`s3`. |
| **G3** S4 evidence-based adopt/reject evaluation (full A/B if implemented); no unjustified complexity | **PASS** | S4 implemented single-pass `cs_5_0` append compaction + `CopyStructureCount` `DrawInstancedIndirect` with preallocation and strong rollback, and received full A/B verification: large GPU gain (5-pair interleaved StarSplat mean `+82.87%` / median `+81.90%`, total GPU `+38.53%`), but atomic append order made additive blending non-deterministic across repeats (candidate RGBA8 repeat bit-identity `1/36` r1v2 and `0/36` r1v3; cross-repeat raw SHA equality `1/36`, `0/36`; max byte diff `2/255` AMD, `1/255` WARP; float max diff up to `0.0137`). It failed 6/38 CTest suites in both Debug and Release (`32/38` pass) including repeated-export byte identity, cubemap/render repeat identity, timer on/off identity, 12 native pixel-identity rows, and generator `reviewSelfChecks` smoke. Verdict **REVERT** (`9ae9f41`); clean S1 post-revert CTest `38/38` Debug & Release passed. Complexity rejected on correctness grounds despite speedup. Evidence in `experiments/s4/`. |
| **G4** Accepted output preserves intended image (bit identity where practical, quantified AMD/WARP, inspected images) | **PASS** | Fresh current main Release runtime (`build/windows-msvc/Release/TheStarsBenchmark.exe`, 3 AMD repeats 20/120 + WARP 2/4) pixels vs pre-S1 `1993eaf` baseline pixels: **`36/36` bit-identical on AMD and `36/36` bit-identical on WARP** (`worstMaxAbsDiffByte=0`, `worstMeanAbsDiffByte=0.0`, `worstRmsByte=0.0`), and `36/36` bit-identical to S1 `variant`. Current cross-repeat raw SHA equality `36/36` and `36/36`. Retained current 1440p and packaged 1440p images inspected via `ReadMediaFile` (`ReadMediaFile` checks below) — clean starfields/bloom, no artifacts. |
| **G5** Main Debug/Release builds and full CTest pass; state/lifetime/allocation, consumer, package, prior checks pass | **PASS** | Main `build/windows-msvc` offline builds: Debug and Release `rc=0`, `warning C` = `0`. Full CTest Release `38/38` PASS (`rc=0`, CTest `94.57 s`); Debug first run `37/38` due solely to `Generator.FolderDialogSmoke` Win32 dialog visibility timeout flake (`time_to_visible_ms=2521.28`, `visible_dialog_count=0`), which then passed targeted rerun (`1/1`, `12.56 s`) and full Debug preset rerun (**`38/38` PASS**, `rc=0`, CTest `208.99 s`). Original first-run log and rerun logs retained separately. Native state restoration, lifetime, zero steady allocation, benchmark runner, export/cubemap, and Python doc/string audits passed. Packages rebuilt to a new directory with hashes/sidecars verified and **all** extracted-package checks PASS (see §3). Repo `test_doc_audit.py` `rc=0` (`9` tests OK). |
| **G6** Rejected code absent, accepted results documented, final changes committed/pushed, quarter-res bloom outside scope | **PASS** | Rejected S2/S3/S4 code verified absent (code review in §1 and fxc asm stride 48 / 172 slots on main Release build). S1 accepted result documented in `CHANGELOG.md` and `PROGRESS_LOG.md` ledgers. All accepted production changes and experiment log commits are already committed and pushed at `9ae9f41` (`HEAD == origin/main`). Only audit deliverables (`PROGRESS_LOG.md` update and this `AUDIT_REPORT.md`) are left uncommitted in working tree per explicit "Do not commit/push" instruction (same convention as prior program audit). Quarter-resolution bloom remains absent (`0` quarter-resolution keyword hits in `src/` or `include/`; Soft bloom remains half-resolution `width / 2U`). |

**Session-level verdict (frozen taxonomy): `CONTINUE`** — all six gates `PASS`; audit passed. Commit/archive of the two audit deliverables and lifecycle move to `.flybywire/finished/` belong to the parent workflow.

## 1. Cumulative Diff Review (`1993eaf..9ae9f41`)

- Total diff: **10 files changed, `+883` / `-6` lines** (`git diff --stat`): 6 session files under `.flybywire/active/2026-12-26_Feature_StarSplatOptimizationAB/` (`ARCHITECTURE_CONTRACT.md`, `GATES.md`, `INVESTIGATION_LOG.md`, `MILESTONES.md`, `PLANNING_WORKSHEET.md` added; `PROGRESS_LOG.md` added/updated) and **exactly 4 non-`.flybywire` files** (`+35` / `-6`):
  - `shaders/StarSplat.vert.hlsl` (`+4` / `-4`)
  - `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` (`+2` / `-2`)
  - `tests/Infrastructure.Tests/D3D11RendererTests.cpp` (`+28` / `-0`, S1 regression block)
  - `CHANGELOG.md` (`+1` / `-0`, S1 `Unreleased` bullet)
- Commits in range (`git rev-list --reverse 1993eaf..9ae9f41`):
  - `a44a1ec` `perf(renderer): draw stars as triangle strips` — sole code/test/docs change commit.
  - `9a37e33` `test(performance): record validation reduction result` — touches **only** `PROGRESS_LOG.md` (S2 log).
  - `40b056b` `test(performance): record packed star record result` — touches **only** `PROGRESS_LOG.md` (S3 log).
  - `9ae9f41` `test(performance): record visibility compaction result` — touches **only** `PROGRESS_LOG.md` (S4 log).
- `git diff a44a1ec..9ae9f41 -- . ':!.flybywire'` is **empty**: production and test code at audited HEAD are byte-identical to accepted S1 commit `a44a1ec`. Public headers (`include/`) and `docs/` files have **zero diff** from `1993eaf` (`publicHeadersUnchanged=True`; S1 changed no public API or external integration contract, so only `CHANGELOG.md` user-facing note was needed). `docs/PERFORMANCE.md` does not state per-pass vertex counts (no stale 6-vertex claim found; programmatic check below).

### S1 Triangle-Strip Topology, Corner Mapping, and State Restoration

- Star pass in `D3D11Renderer.cpp` sets `D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP` and `DrawInstanced(4, Impl_->CatalogCount, 0, 0)`. Programmatic counts across `D3D11Renderer.cpp`: `TRIANGLESTRIP` occurrences = `1` (only Star pass), remaining `TRIANGLELIST` occurrences = `3` (composite and Soft prefilter/blur passes unchanged); `DrawInstanced(6,` absent; `IASetInputLayout(nullptr)` retained.
- `StarSplat.vert.hlsl`: `vertexID` bound `>= 4u` (guards `instanceID >= CatalogCount || vertexID >= 4u`); `u = (vertexID == 1u || vertexID == 3u) ? 1.0f : 0.0f`, `v = (vertexID == 2u || vertexID == 3u) ? 1.0f : 0.0f` -> vertex IDs `0, 1, 2, 3` map to UV `(0,0), (1,0), (0,1), (1,1)`. Strip triangles as unordered UV sets = `[[[0.0, 1.0], [1.0, 0.0], [1.0, 1.0]], [[0.0, 0.0], [0.0, 1.0], [1.0, 0.0]]]` — programmatically verified equal (`stripCoversExactSameTwoTriangles=True`) to the two baseline 6-vertex-list triangles `{(0,0),(1,0),(0,1)}` and `{(0,1),(1,0),(1,1)}` (same projected quad area and winding orientation).
- Caller state restoration: `D3D11RenderStateScope.h`/`.cpp` have **zero diff** from `1993eaf` (`renderStateScopeUnchangedSinceBaseline=True`) and still capture/restore topology, input layout, VB0/IB, VS/PS shaders and CB0, PS sampler0, VS/PS SRV slots 0..15, blend/depth/rasterizer/viewports, and RTVs/DSV. `Render` wraps execution in `D3D11RenderStateScope stateScope(Impl_->Context)` (destructor RAII on failure paths plus explicit `stateScope.Restore()` before success return). Added S1 test in `D3D11RendererTests.cpp` verifies caller `TRIANGLESTRIP` topology and full `StateSnapshot` state restored after `Render` and off-axis diagonal star centroid matches CPU `ProjectStar` within `0.08 px` — ran and passed in CTest suites (`D3D11RendererTests` passed in both full Debug reruns and Release first run).

### Catalog, Rotation, Flux, Exposure, and CPU/HLSL Layout Cross-Check

- `GpuStarData` remains 48 bytes (`static_assert(sizeof(GpuStarData) == 48` present; main Release fxc asm `$Element` `Offset: 0 Size: 48` verified). Programmatic offsets: `SourceId` 0, `DistancePc` 4, `SpectralType` 8, `Flags` 12, `Direction` 16, `ApparentMagnitude` 28, `Color` 32, `TemperatureK` 44 — matches `StarData` in `ShaderLayout.hlsli` (unchanged from baseline).
- `StarSplatConstantsData` / `StarSplatConstants` remain 96 bytes (`packoffset` layout unchanged from baseline); `RenderStatistics.h` and `RenderPass` enum unchanged (`RenderPass::StarSplat = 0` etc. unchanged; S4 never modified `D3D11GpuTimer`).
- Catalog & rotation: `SetCatalog` uploads unrotated `star.Direction` and snapshots `Impl_->CatalogRotation = candidateRotation` from `Metadata().Rotation`; VS applies `RotateCatalogDirection(star.Direction, CatalogRotationDegrees)` (X then Y then Z); CPU visible-count loop uses `RotateDirection(star.Direction, Impl_->CatalogRotation)` + `ProjectStar` on same camera basis.
- Flux / exposure / output: flux computed in VS as `pow(10.0f, -0.4f * star.ApparentMagnitude)`, exposure applied once in star splat (`exp2(Exposure)`); `StarSplat.pixel.hlsl`, `ShaderLayout.hlsli`, `ClassicComposite.hlsl`, `SoftComposite.hlsl`, `D3D11GpuTimer.h/.cpp` all have **zero diff** from `1993eaf` (`rendererInputsUnchangedFilesEmptyDiff=True`). E1/E2/E6/E7 behavior preserved (pass masks and zero-bloom path tested by passing `D3D11GpuTimerTests` and `D3D11RendererTests`).

### Absence of Rejected S2 / S3 / S4 Code (Programmatic Checks)

- **S2 (validation reduction)** absent: `StarSplat.vert.hlsl` `isfinite(` call count is `18`, identical to baseline `18`; only vertexID bound and UV lines differ from `1993eaf` (diff hunks shown above). `ComputeSigmaPixels()` and full CB/star/rotation/view/NDC/flux finite guards present. S2's post-revert code == baseline checks.
- **S3 (28-byte packed records)** absent: `sizeof(GpuStarData) == 48` static_assert, all 8 fields at original offsets, main Release fxc asm `$Element` stride `Size: 48` verified; `isfinite` and field reads unchanged; `D3D11NativeSafetyTests` original `S03` 6 CB ordinals intact.
- **S4 (compute visibility compaction / indirect draw)** absent: `shaders/StarSplatCompact.compute.hlsl` absent; `0` hits for `AppendStructuredBuffer`, `CopyStructureCount`, `DrawInstancedIndirect`, `StarIndices`, `VisibleIndices`, or `StarSplatCompact` across all `.cpp`/`.h`/`.hlsl`/`.hlsli` files in `src/`, `shaders/`, and `include/`; `D3D11RenderStateScope` has no compute members; `D3D11ResourceFactory` has no `CreateComputeShader`; `cmake/shaders.cmake` StarSplat bundle `SYMBOLS` only `kStarSplatVertexShader;kStarSplatPixelShader`; `D3D11NativeSafetyTests` `totalFactoryCalls == 18U`; `CHANGELOG.md` and `docs/INTEGRATION.md` contain no S3/S4 candidate notes. Main Release fxc VS slots = **`172`** (S1 expected) and generated CS `.cso` removed.
- **Quarter-resolution bloom**: `quarter` keyword matches in `src/` and `include/` = `0` (empty list `[]`); half-resolution `width / 2U` Soft intermediates unchanged.

## 2. Main Build and Full CTest Results (`build/windows-msvc`)

- Original `build/windows-msvc/CMakeCache.txt` backed up before configure (exact bytes and `mtime_ns`). Offline configure command: `cmake --preset windows-msvc -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` -> `rc=0` (`1.09 s` on clean rerun script, `0.96 s` initial pass), `fxc` SDK `10.0.26100.0`. Verified `FETCHCONTENT_FULLY_DISCONNECTED:BOOL=ON` in cache during builds/tests -> dependencies were built offline from cached `_deps` (`imgui` `1ddd7ee13d12cf2663ca175141e38398fab39711`, `nlohmann_json` `55f93686c01528224f448c19128836e7df245f72`; `_deps` HEADs and clean git status unchanged after tests).
- Raw commands/results (logs in `build/star-splat-ab/audit/main_*.log`; summary in `main_build_and_ctest.json`):

| Step | Command | rc | Wall (s) | Result |
|---|---|---:|---:|---|
| Offline configure | `cmake --preset windows-msvc -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` | 0 | 1.09 | Configured offline; cache flag `ON` during builds/tests |
| Build Debug | `cmake --build --preset windows-msvc-debug --parallel` | 0 | 2.18 (initial full S1 compile pass 11.7 s) | Built generator, benchmark, tests; `warning C` = 0 |
| Build Release | `cmake --build --preset windows-msvc-release --parallel` | 0 | 2.64 (initial full S1 compile pass 18.54 s) | Built generator, benchmark, tests; `warning C` = 0 |
| Bootstrap version Debug | `build/windows-msvc/Debug/TheStarsGenerator.exe --version` (isolated APPDATA) | 0 | 0.02 | Exact `'TheStars Generator 0.1.0\n'`, stderr `''`, 0 APPDATA files |
| Bootstrap version Release | `build/windows-msvc/Release/TheStarsGenerator.exe --version` (isolated APPDATA) | 0 | 0.02 | Exact `'TheStars Generator 0.1.0\n'`, stderr `''`, 0 APPDATA files |
| Full CTest Release (first run) | `ctest --preset windows-msvc-release` (repo root CWD, isolated APPDATA) | 0 | 94.6 | `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) =  94.57 sec` |
| Full CTest Debug (first run) | `ctest --preset windows-msvc-debug` (repo root CWD, isolated APPDATA) | 8 | 207.28 | `97% tests passed, 1 tests failed out of 38`, `Total Test time (real) = 207.23 sec` |
| Targeted Debug rerun of failed test | `ctest --preset windows-msvc-debug -R "^Generator.FolderDialogSmoke$" --output-on-failure` | 0 | 12.61 | `100% tests passed, 0 tests failed out of 1`, `Total Test time (real) =  12.56 sec` |
| Full CTest Debug (full rerun) | `ctest --preset windows-msvc-debug --output-on-failure` | 0 | 209.04 | `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) = 208.99 sec` |

### Intermittent Failure and Rerun Evidence (Recorded Verbatim)

- **Intermittent failure (1 of 38 tests, first full Debug preset run only)**: `Generator.FolderDialogSmoke` (`Test #3`, duration `11.55 s`), failure line `3/38 Test  #3: Generator.FolderDialogSmoke ..........................***Failed  Required regular expression not found. Regex=[FolderDialogSmoke passed` followed by exact output:

```text
FolderDialogSmoke FAILED: visible folder dialog check failed: {"entry": "starfield", "click_xy": [1269, 355], "visible_dialog_count": 0, "time_to_visible_ms": 2521.28, "native_snapshot_at_1p2s": [], "native_hash32770_details_at_failure": []}
{"window":{"client":[1600,900],"foreground":true,"initial_main_responsive":true},"exception":"visible folder dialog check failed: {\"entry\": \"starfield\", \"click_xy\": [1269, 355], \"visible_dialog_count\": 0, \"time_to_visible_ms\": 2521.28, \"native_snapshot_at_1p2s\": [], \"native_hash32770_details_at_failure\": []}","child_returncode_before_failure_cleanup":null,"child_returncode_after_failure_cleanup":0,"temp_dir_removed":true}
```

- **Diagnosis**: Win32 common folder dialog automation did not observe a visible dialog within `2521.28 ms` (`visible_dialog_count=0`, `native_snapshot_at_1p2s=[]`); window was foreground and responsive, child process cleaned up cleanly (`child_returncode_after_failure_cleanup: 0`, `temp_dir_removed: true`). This is the same UI-automation timing flake already recorded in S1's ledger (`Release after single FolderDialogSmoke dialog-timeout flake rerun`); it exercises the folder-picker dialog and is unrelated to Star Splat rendering or catalog code (production code here is byte-identical to S1).
- **Reruns**: targeted single-test Debug rerun passed `1/1` (`rc=0`, CTest `Total Test time (real) =  12.56 sec`); subsequent **full** Debug preset CTest rerun passed **`38/38`** (`rc=0`, CTest `Total Test time (real) = 208.99 sec`, wall `209.04 s`). First-run log `main_ctest_Debug.log` and first-run summary fields were preserved unmodified; rerun logs `main_ctest_Debug_FolderDialogSmoke_targeted_rerun.log` and `main_ctest_Debug_rerun.log` retained separately. Release full CTest passed `38/38` on its first run (`rc=0`).
- **Audit harness notes (non-test events, 0 tests executed / excluded from pass counts)**: an initial script attempt ran `ctest --preset` from an isolated CWD lacking `CMakePresets.json`; CTest exited in `0.05 s` with `Could not read presets` before discovering any tests. Corrected to run presets from repo root with isolated `APPDATA` environment. The first (pre-S1-HEAD) build outputs are superseded by the retained current logs above; all builds from `build/windows-msvc` reported in the table were compiled at `9ae9f41` (code identical to `a44a1ec`).

### Cache and C28 Restoration

- After all builds, CTests, and package `cmake --install`: `CMakeCache.txt` restored to exact original bytes, size, and `mtime_ns` (`cacheRestoredExactBytesSizeMtime=True`). `build/c28-real-export` restored from pre-audit byte/mtime copy — verified by protected manifest with **`0` mismatches** across `3019` protected files (`missing=0`, `extra=0`). One leftover system temp directory `thestars_c38_cli_nfig5e4o` created during CTest window was found and removed (recorded in `preservation_summary.json`).

## 3. Package Rebuild and Separate Package Verification

- Rebuilt with `python -B tools/build_release_package.py --repo-root <repo> --build-dir <repo>/build/windows-msvc --cmake <cmake.exe> --out-dir <repo>/build/star-splat-ab/final-packages` into a **new retained directory** so both historical package directories (`build/release/` and `build/optimization-ab/final-packages/`) were never touched. At package build time `git status --short` was **completely clean** (`gitStatusCleanAtPackageBuild=True`, clean `9ae9f41` tree). Builder `rc=0`, wall `5.74 s`; builder staging temp dirs `0` leftovers; `thestars_c41_stage_*` under `build/` = `0` after cleanup.
- Builder checks passed internally (pins in `dependencies.cmake` and notices and local `_deps` git HEADs, 21 public headers, `TheStars::Infrastructure` absent from exported targets, staged README == `PackageREADME.md`, asset file list & byte equality, staged forbidden checks). `.sha256` sidecars and `SHA256SUMS.txt` were written in `final-packages/` and re-verified against recomputed SHA-256 (`sidecarsMatch` all True, `sha256SumsVerified=True`).

| Package file | New SHA-256 | New size (bytes) | Members | New hash distinct from all historical |
|---|---|---:|---:|---|
| `TheStarsGenerator-0.1.0-win-x64.zip` | `e4a5a361ba73d4d0bd0e8e7baa8ab35e2bb5ba034b8526570e4bff2dcc2deb47` | `63,121,498` | 69 | True |
| `TheStars-0.1.0-source.zip` | `666e0e9a3f1d711330094e78eee8ca1de6ac7a3edbff6a227effb1f516ab1b0b` | `61,993,023` | 350 | True |

- Historical packages preserved separately (verified byte-for-byte and `SHA256SUMS.txt` unchanged, plus `0` protected-manifest mismatches):
  - `build/release/`: binary `0570c9b08f4f0181573d013abaee214c0018cdc680ce3c84d81d3121200c4899` (`63,087,987` B), source `2ea63e8bb8a2c1554add89bc9d0595a059120b14646285953bc6cf014b321591` (`61,326,491` B), historical acceptance JSON untouched.
  - `build/optimization-ab/final-packages/`: binary `e0ef51f3c2a19ab1235cb30aed1f47747f363a5a0d375b7c6945cc7c7a64abac` (`63,121,400` B), source `3ce84126f45d8db6902f59875cd5df788a79819f8b647dde455f23db9b1bdc54` (`61,896,268` B).

Separate verification on extracted archives (`package_verification.json` verdict **`PASS`**, `package_runtime_results.json`; temporary extraction and run outputs deleted with `audit_scratch`):

| Check | Raw result |
|---|---|
| Zip path safety & forbidden member checks (`find_forbidden` from builder) | 0 absolute/`..`/backslash/drive-letter paths; binary 69 file members, source 350 file members; 0 forbidden binary members, 0 forbidden source members, **0** `.flybywire/active` (non-finished `.flybywire`) members in source |
| Source provenance vs `9ae9f41` git blobs | **350/350** content-identical after CRLF normalization; `349` raw byte-identical, `1` CRLF-only difference (`['src/Infrastructure/Generator/ImGuiDx11Backend.cpp']`); source zip path set == **exact set of all 350 non-active-flybywire tracked files at `9ae9f41`** (`sourceZipExactHeadNonActiveFileSetMatch=True`). Member count is `350` vs prior audit's `343` solely because the prior session's 7 markdown files moved from `.flybywire/active/` into `.flybywire/finished/` (`.flybywire/finished/2026-12-26_Feature_RenderingOptimizationAB/ARCHITECTURE_CONTRACT.md` directory, verified `True`). |
| Extracted `TheStarsGenerator --version` | `rc=0`, stdout `'TheStars Generator 0.1.0\n'`, stderr `''` |
| Extracted `TheStarsGenerator --smoke` (isolated smoke env) | `rc=0`, exact expected stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'`, stderr `''`, uses extracted package `RealSky.bin` = `True`, preview BMP `5,760,054` B, metrics subset `{'rotationFrameUploadsAdded': 0, 'rendererRestoredBitExact': 1, 'requestedMismatchBytes': 0, 'tempExportUploads': 1, 'exportRestoreUploads': 1}` |
| Extracted `TheStarsBenchmark --smoke --driver hardware` | `rc=0`, report `{'complete': True, 'mode': 'smoke', 'referenceGrade': False, 'completedScenarioCount': 16, 'expectedScenarioCount': 16, 'failedScenarioIds': []}`, stderr `''` |
| Extracted `TheStarsBenchmark --custom` (1080p/1440p, `proc50k`, Classic/SoftHdr, Legacy/Angular; 5 warmup/20 frames) | `rc=0`, report `{'complete': True, 'mode': 'custom', 'referenceGrade': False, 'completedScenarioCount': 8, 'expectedScenarioCount': 8}`, 8 scenarios `['1920x1080_proc50k_classic_legacy', '1920x1080_proc50k_classic_angular', '1920x1080_proc50k_softhdr_legacy', '1920x1080_proc50k_softhdr_angular', '2560x1440_proc50k_classic_legacy', '2560x1440_proc50k_classic_angular', '2560x1440_proc50k_softhdr_legacy', '2560x1440_proc50k_softhdr_angular']`; `passGpu` `expectedActive`/`valid` and sample counts all consistent (`activeSampleCounts=[20]`, `passConsistencyErrors=[]`) |
| Extracted `TheStarsBenchmark --custom --bloom-intensity 0` (1440p SoftHdr Legacy/Angular) | `rc=0`, report `{'complete': True, 'mode': 'custom', 'referenceGrade': False, 'completedScenarioCount': 2}`, `bloomIntensity=0.0` all, StarSplat & Composite active/valid and other 4 passes inactive/`sampleCount=0` (`badChecks=[]`) |
| Packaged `tools/benchmark_pixels.py pack` & `tools/validate_catalog.py` | `pack` `rc=0` (`Packed 8 pixel scenarios to C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\audit_scratch\pkg_bench_pixels (raw .rgba scratch deleted)`); `validate_catalog.py` `rc=0` (`Validation passed: C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\audit_scratch\pkg_extract\bin\assets\catalogs\RealSky.bin (109400 stars).`) |
| External `find_package` consumer from **packaged** `docs/INTEGRATION.md` §2 snippets | Configure/build/run `rc=[0, 0, 0]`, exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, run CWD files `[]` |
| Docs relative links & anchors (`test_doc_audit.py` helpers and `PackageREADME` rules) | Binary package: 10 md files, 107 links/anchors checked, **0 errors**, `plainHttpCount=0`. Source package: 97 md files, 157 links/anchors checked, **0 errors**, `plainHttpCount=0`. |
| Licenses & notices (both packages) | `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md` present and **byte-identical** to repo root in both; `CC BY-SA 4.0`, `NonCommercial`, and both dependency pins present |
| Forbidden files after running exes and Python tools | `PYTHONDONTWRITEBYTECODE=1` and `-B` used: **0** forbidden files on extracted trees after runs, `pycacheOrPycCount=0` |
| Isolation during package runs | Total isolated non-smoke APPDATA files created = `0`; real APPDATA verified unchanged afterwards. Packaged `--smoke` review metrics passed (`rendererRestoredBitExact=1`, `rotationFrameUploadsAdded=0`). |
| Repo `test_doc_audit.py` | `rc=0` (`Ran 9 tests ... OK`) |

- **Package verification harness notes**: verification checks were initially run with a link helper that resolved `cmake/PackageREADME.md` template links against `cmake/` instead of package root and applied `PackageREADME` forbidden-piece rules to the source package's root `README.md` (flagging 25 false errors); fixed to match `test_doc_audit.py` lines 389–400 exactly and re-verified against the same zip bytes. A `--verify-only` re-run that did not clear prior benchmark/pack output directories hit the tools' built-in overwrite refusal (`Report output file already exists (pass --overwrite to replace)`); output dirs were cleaned and verification re-run from fresh directories with all checks passing (`PASS`). Neither issue involved production code or changed package contents/hashes.

## 4. Current Runtime Image and Timing Gain (S1 Only — Rejected Gains Excluded)

### Fresh Current Main Release Benchmark Runs

- Executable: `build/windows-msvc/Release/TheStarsBenchmark.exe` (fresh main Release build at `9ae9f41`), GPU AMD Radeon RX 6750 XT driver `32.0.21045.29003`. Ran standard 36-scenario matrix (`1920x1080,2560x1440,3840x2160` × `proc50k,bundled400k,proc500k` × `classic,softhdr` × `legacy,angular`) on AMD with **20 warmup / 120 measured frames × 3 independent process repeats**, plus WARP coverage (2 warmup / 4 frames, 36/36). All runs `rc=0`, `complete=True`, `referenceGrade=False`, `36/36` scenarios, `0` isolated APPDATA files created.

| Run | rc | Wall (s) | Scenarios | `complete` / `referenceGrade` | Exact stdout |
|---|---:|---:|---:|---|---|
| `audit_hw_1` | 0 | 10.65 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\audit\runtime_current\hardware\repeat_1` |
| `audit_hw_2` | 0 | 10.55 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\audit\runtime_current\hardware\repeat_2` |
| `audit_hw_3` | 0 | 10.56 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\audit\runtime_current\hardware\repeat_3` |
| `audit_warp` | 0 | 63.01 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\audit\runtime_current\warp\timing` |

- Current cross-repeat raw `.rgba` SHA equality (computed before packing): `r1EqR2=36`, `r1EqR3=36` (`36/36`).
- Current pixels vs pre-S1 `1993eaf` baseline pixels (`experiments/s1/baseline/hardware/pixels` and `.../warp/pixels`): AMD **`36/36` bit-identical** (`allBitIdentical=True`, worst max/mean/RMS = `0/0.0/0.0`), WARP **`36/36` bit-identical** (`allBitIdentical=True`). Current AMD pixels vs S1 `variant` pixels also `36/36` bit-identical.
- Visual inspection (`ReadMediaFile`) of retained current 1440p images:
  - `audit/runtime_current/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B, sha256 `c608a8dc4e3e46fc17765d619628b49f82739747659b4e71cd41c24ef373ec5c`) — byte-identical SHA-256 to S1 `variant` PNG; clean starfield and soft bloom on black, no artifacts.
  - `audit/runtime_current/hardware/pixels/2560x1440_bundled400k_classic_angular.png` (`120,365` B, sha256 `0d3cd8e7efe021d3bfa46b17556e460774312910c4bc30ccb69d45a1935c2f83`) — clean Classic angular starfield, no artifacts.
  - Packaged binary custom 1440p output (packed by packaged `benchmark_pixels.py`, copied to `build/star-splat-ab/audit/package_1440p_2560x1440_proc50k_softhdr_legacy.png`, `78,911` B, sha256 `32575943b62da5cc8b2f9a9b64a9ebdee0b9f1ba25b992bdc2f8f77aade3a2d1`): clean star points and bloom on black, no artifacts.

### Timing Gain Kept Strictly Scoped

1. **Original accepted S1 A/B measurement** (`experiments/s1/s1_ab_analysis.json`, S1 candidate `a44a1ec` vs fresh pre-S1 `1993eaf` baseline, 3 AMD repeats each at 20/120):
   - StarSplat pass gain: mean **`+35.6889%`**, median `33.1799%` (range `+32.3388%` to `+45.3415%`), mean pass ms `0.332479 -> 0.221707`.
   - Total GPU gain: mean **`+19.1228%`**, median `21.9487%`; CPU submit mean gain `+13.7807%`.
2. **Fresh Phase 3 audit re-measurement of current main Release runtime** (`build/windows-msvc/Release/TheStarsBenchmark.exe` at `9ae9f41`, code identical to S1) vs the retained 3 pre-S1 `1993eaf` baseline runs on the same AMD driver — confirms the S1 gain persists unchanged in the final runtime:

| Group | n | StarSplat gain % mean / med / min / max | StarSplat mean ms pre-S1 -> current | StarSplat gain/SE med | Total GPU gain % mean / med / min / max | Total GPU mean ms pre-S1 -> current |
|---|---:|---|---|---:|---|---|
| All 36 | 36 | +35.8941 / +33.1463 / +32.5700 / +45.1397 | 0.332479 -> 0.221673 | 1295.06 | +19.7642 / +22.0760 / +4.5965 / +29.4127 | 0.523295 -> 0.408323 |
| 1080p 12 | 12 | +35.0939 / +32.8455 / +32.5700 / +42.0146 | 0.335942 -> 0.224775 | 821.40 | +23.8588 / +26.7334 / +12.0138 / +29.4127 | 0.436402 -> 0.320903 |
| 1440p 12 | 12 | +36.6932 / +33.1628 / +32.9397 / +45.1397 | 0.330551 -> 0.219822 | 928.22 | +19.6969 / +24.4382 / +6.3985 / +27.2400 | 0.488876 -> 0.375668 |
| 4K 12 | 12 | +35.8950 / +33.1463 / +32.9410 / +41.7361 | 0.330943 -> 0.220421 | 2763.85 | +15.7368 / +19.7735 / +4.5965 / +23.0133 | 0.644609 -> 0.528399 |
| 1440p Classic 6 | 6 | +36.3608 / +33.1753 / +32.9397 / +43.7395 | 0.331202 -> 0.220321 | 860.49 | +20.9662 / +26.4164 / +9.1182 / +27.2400 | 0.459238 -> 0.345990 |
| 1440p SoftHdr 6 | 6 | +37.0257 / +33.1587 / +32.9486 / +45.1397 | 0.329901 -> 0.219323 | 1556.37 | +18.4276 / +24.0593 / +6.3985 / +24.8381 | 0.518513 -> 0.405346 |

- Interpretation: current runtime reproduces S1's accepted gain (`all36` StarSplat `+35.89%` vs S1's original `+35.69%`, total GPU `+19.76%` vs S1's original `+19.12%`; 1440p StarSplat `+36.69%` and total GPU `+19.70%`), with all group median `gain/SE` in the hundreds (`~928–2764` for StarSplat) — far above run-to-run noise.

### Rejected Candidates — Explicitly NOT Part of Runtime Gain

| Candidate | Verdict | Rejected candidate's measured effect (historical experiment evidence only) | Present in `9ae9f41` runtime? |
|---|---|---|---|
| S2 (remove/hoist VS `isfinite` checks) | REVERT | Interleaved StarSplat mean `+0.16%` / median `+0.04%`, total GPU mean `+0.04%` (neutral). | **No** (`18` `isfinite` calls in VS, same as pre-S1 baseline). |
| S3 (48B -> 28B packed star stride) | REVERT | StarSplat mean `-2.93%` / median `-0.08%`, total GPU `+0.04%`; upload reductions within noise. | **No** (48-byte stride in C++ and main Release fxc asm). |
| S4 (compute visibility compaction + indirect draw) | REVERT | Large pass speedup (`+82.87%` interleaved StarSplat mean, `+38.53%` total GPU mean) **rejected** because atomic append order broke frame-to-frame determinism and 6/38 CTest suites. | **No** (no compute shader, no indirect draw, `DrawInstanced(4, ...)` direct). **Compaction's performance gain is NOT claimed in the accepted runtime.** |

## 5. Preservation, Cache Restoration, and Cleanup

- `CMakeCache.txt` in main `build/windows-msvc` restored to exact original bytes, size, and `mtime_ns` after offline builds/tests and package `cmake --install` (`cacheRestoredExactBytesSizeMtime=True`; offline flag verified `ON` during builds). Main built Debug/Release runtimes remain in `build/windows-msvc`.
- `build/c28-real-export` restored from pre-audit copy with exact bytes and `mtime_ns`.
- `build/star-splat-ab/work/` (including isolated S1–S4 `work/build` tree) was **deleted entirely**. Temporary audit scratch `build/star-splat-ab/audit_scratch/` (scripts, manifests, backups, extracted packages, consumer builds, smoke/benchmark scratch) was also **deleted entirely** after saving results to `build/star-splat-ab/audit/`.
- Post-scratch-removal protected manifest check re-run independently: **`3019` protected files** (all prior `build/` artifacts outside `windows-msvc`, `star-splat-ab/audit`, and `star-splat-ab/final-packages` — including `experiments/s1`–`s4` evidence, `build/optimization-ab` baselines/experiments/audit/final-packages, `build/release` historical packages & acceptance JSON, `build/benchmarks`, `build/c28-real-export`, other prior artifact dirs) verified with **`0` SHA-256/size/`mtime_ns` mismatches, `0` missing, `0` extra** (re-verified after `audit_scratch` deletion with `missing=0 extra=0 mismatches=0`).
- Historical packages in both `build/release/` and `build/optimization-ab/final-packages/` remain byte-identical with matching historical `SHA256SUMS.txt` (`historicalPackageChecksumsUnchanged` all `True`).
- `build/star-splat-ab/` children after cleanup: **`['audit', 'experiments', 'final-packages']`** (`work` and `audit_scratch` absent).
- Real APPDATA: `session.json` and `settings.json` sha256/size/`mtime_ns` exact, directory listing unchanged `['session.json', 'settings.json']`, `C:\Users\Matt\Documents\TheStars` absent (`realAppDataExact=True`). Frozen `GATES.md` sha256/size/`mtime_ns` exact unchanged. `_deps` HEADs and clean git status unchanged. `__pycache__` and `.pyc` = **`0`** repo-wide (checked outside `.git` with `python -B`).
- Git status after this audit report and `PROGRESS_LOG.md` update: only the two audit deliverables (`M .flybywire/active/2026-12-26_Feature_StarSplatOptimizationAB/PROGRESS_LOG.md` and `?? .flybywire/active/2026-12-26_Feature_StarSplatOptimizationAB/AUDIT_REPORT.md`); `HEAD` remains `9ae9f41` (`HEAD == origin/main`). No commits, no pushes.

## 6. Residual Concerns and Non-Blocking Notes

1. **Audit deliverables uncommitted by instruction**: accepted production changes are committed and pushed at `9ae9f41` (`origin/main`), while `PROGRESS_LOG.md` and `AUDIT_REPORT.md` are intentionally left uncommitted per explicit "Do not commit/push" instruction. Parent workflow controls committing/archiving session artifacts and updating master index/lifecycle.
2. **Intermittent `Generator.FolderDialogSmoke` UI-automation flake**: failed once in full Debug CTest on Win32 dialog visibility timing (`2521.28 ms`, `visible_dialog_count=0`), then passed targeted rerun and a full `38/38` Debug CTest rerun. Same flake pattern previously observed and recorded in S1. No production change made (unrelated to star rendering). Also one system-temp CLI test directory (`thestars_c38_cli_nfig5e4o`) was left behind by `CLI.TheStarsBenchmark` cleanup and removed by this audit — non-blocking test-hygiene note.
3. **Inherited minor comment-only note (unchanged from prior audit)**: `include/TheStars/D3D11/D3D11Renderer.h` `GetStatistics` doc comment's "other 5 passes valid" phrasing applies to nonzero `SoftHdr`; with E7 `BloomIntensity == 0.0` only `StarSplat` and `Composite` are valid (accurately stated in adjacent `Render` comment, `CHANGELOG.md`, `docs/`, and tests). Non-blocking; production comments not modified under the no-production-change rule.
4. **Measurement scopes**: timing percentages reported here apply to offscreen GPU pass/total timings on AMD Radeon RX 6750 XT driver `32.0.21045.29003` at 20 warmup / 120 frames against pre-S1 `1993eaf` on the same driver; offscreen frame intervals are non-present cadence, not vsync display FPS. S4's rejected atomic-compaction speedup is explicitly excluded from runtime claims.

## 7. Final Paths

- **Audit report**: `.flybywire/active/2026-12-26_Feature_StarSplatOptimizationAB/AUDIT_REPORT.md` (session remains active; parent controls archival to `.flybywire/finished/`).
- **Session log**: `.flybywire/active/2026-12-26_Feature_StarSplatOptimizationAB/PROGRESS_LOG.md`
- **Retained audit evidence**: `build/star-splat-ab/audit/` (`code_and_layout_review.json`, `main_configure_offline.log`, `main_build_Debug.log`, `main_build_Release.log`, `main_build_and_ctest.json`, `main_ctest_Debug.log` [first-run flake preserved], `main_ctest_Debug_FolderDialogSmoke_targeted_rerun.log`, `main_ctest_Debug_rerun.log`, `main_ctest_Release.log`, `package_build_result.json`, `package_verification.json`, `package_runtime_results.json`, `package_1440p_2560x1440_proc50k_softhdr_legacy.png`, `current_timing_and_pixel_check.json`, `pixel_comparison_current_vs_pres1_amd.json`, `pixel_comparison_current_vs_pres1_warp.json`, `pixel_comparison_current_vs_s1variant_amd.json`, `runtime_current/` [fresh current AMD 3-repeat & WARP reports, packed pixel bundles, noise summary], `preservation_summary.json`).
- **Final rebuilt packages** (with `.sha256` sidecars and verified `SHA256SUMS.txt`):
  - Binary: `build/star-splat-ab/final-packages/TheStarsGenerator-0.1.0-win-x64.zip` (SHA-256 `e4a5a361ba73d4d0bd0e8e7baa8ab35e2bb5ba034b8526570e4bff2dcc2deb47`)
  - Source: `build/star-splat-ab/final-packages/TheStars-0.1.0-source.zip` (SHA-256 `666e0e9a3f1d711330094e78eee8ca1de6ac7a3edbff6a227effb1f516ab1b0b`)
- **Main built runtimes** (fresh `build/windows-msvc` Debug and Release builds at `9ae9f41`):
  - Generator: `build/windows-msvc/Debug/TheStarsGenerator.exe` and `build/windows-msvc/Release/TheStarsGenerator.exe`
  - Benchmark: `build/windows-msvc/Debug/TheStarsBenchmark.exe` and `build/windows-msvc/Release/TheStarsBenchmark.exe`
  - Generator CLI: `build/windows-msvc/Debug/TheStarsGenerate.exe` and `build/windows-msvc/Release/TheStarsGenerate.exe`
