# Progress Log: Star Splat Optimization A/B Program
## Date: 2026-12-26

### Phase 0 — Scope

- User authorized the same A/B process for Star Splat candidates. Quarter-resolution bloom remains shelved.
- Scope: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md).

### Phase 1 — Architecture

- Contracts: [PLANNING_WORKSHEET.md](PLANNING_WORKSHEET.md), [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md), [MILESTONES.md](MILESTONES.md).
- Frozen gates: [GATES.md](GATES.md).

### Experiment Ledger

| ID | Change | Evidence | Verdict |
|---|---|---|---|
| S1 | Four-vertex triangle strip | Fresh 36-scenario A/B vs pre-S1 `1993eaf` in isolated offline build: StarSplat gain mean `+35.69%` (min `+32.34%`), total GPU mean `+19.12%`; fxc approx VS slots `177 -> 172`; pixels `36/36` bit-identical on AMD & WARP; focused `12/12` and full CTest `38/38` Debug & Release (Release after single `FolderDialogSmoke` dialog-timeout flake rerun); consumer/smoke PASS. | Done — **ACCEPT** (uncommitted for parent commit) |
| S2 | Reduce redundant hot-shader validation | VS fxc slots `172 -> 85` (`-87`), but 5-pair interleaved timing neutral: StarSplat mean gain `+0.16%` (median `+0.04%`), total GPU mean `+0.04%`. Pixels `36/36` bit-identical on AMD & WARP; cross-binary extreme parity `12/12` cases and `6/6` invalid checks exact on AMD & WARP. Candidate added test assertion failed on finite `3.4e38` color grouping (all pre-existing tests passed); reverted 4 candidate files to `a44a1ec`, post-revert CTest `38/38` Debug & Release and consumer/smoke PASS. | Done — **REVERT** |
| S3 | Pack GPU star records | 48B -> 28B stride verified in fxc asm and D3D11 `GetDesc`, pixels `36/36` bit-identical on AMD & WARP, candidate CTest `38/38` Debug & Release and consumer/smoke PASS. Render timing neutral (StarSplat mean `-2.93%`/median `-0.08%`, total GPU mean `+0.04%`); interleaved upload mean reductions `2.79%`/`1.12%`/`1.37%` within noise (`paired t` `1.08`–`1.20`). Reverted 5 candidate files to `9a37e33`; post-revert CTest `38/38` PASS. | Done — **REVERT** |
| S4 | GPU visibility compaction evaluation | Implemented single-pass `cs_5_0` append compaction + `CopyStructureCount` indirect 4-vertex strip draw inside `StarSplat` timing. Large GPU gains (5-pair interleaved StarSplat `+82.87%` mean / `+81.90%` med, total GPU `+38.53%` mean) BUT non-deterministic additive order: candidate RGBA8 repeat bit-identity `1/36` (r1v2) / `0/36` (r1v3), 6/38 CTest suites fail on both Release & Debug (full `32/38` both; export repeat bytes, cubemap/render repeat identity, timer on/off identity, 12 native pixel-identity rows, generator `reviewSelfChecks` smoke all fail). Reverted 12 tracked files + new CS source; clean S1 `40b056b` rebuilt and post-revert CTest `38/38` Debug & Release and consumer/smoke/doc audit PASS. | Done — **REVERT** |

### Gate Evidence

| Gate | Verdict | Raw Evidence |
|---|---|---|
| G1 | PASS | Fresh same-driver pre-S1 (`1993eaf`) baseline retained (`experiments/s1/baseline/`: 3 AMD repeats 20/120 + noise summary + AMD/WARP pixels; cross-repeat SHA `36/36`); every candidate S1–S4 also captured fresh paired baseline (`s2/baseline`, `s3/baseline`, `s4/baseline`) with 3 AMD repeats + WARP + noise summary before edits. |
| G2 | PASS | S1 **ACCEPT** (StarSplat mean `+35.69%`, total GPU `+19.12%`, pixels `36/36` AMD/WARP bit-identical, committed `a44a1ec`); S2 **REVERT** (neutral `+0.16%` StarSplat; log `9a37e33`); S3 **REVERT** (28B pack neutral render/upload within noise; log `40b056b`). Full isolated A/B evidence in `experiments/s1`–`s3` and `PROGRESS_LOG.md`. |
| G3 | PASS | S4 implemented and given full A/B verification: large GPU gain (interleaved StarSplat `+82.87%` mean) but non-deterministic atomic additive order (candidate repeat bit-identity `1/36` and `0/36`; 6/38 CTest suites failing both configs) -> **REVERT** to clean S1; log `9ae9f41`, evidence in `experiments/s4/`. Added complexity rejected despite speedup. |
| G4 | PASS | Fresh current main Release runtime pixels vs pre-S1 `1993eaf` baseline: **`36/36` bit-identical AMD and `36/36` bit-identical WARP** (`max=0, mean=0, rms=0`), also `36/36` vs S1 variant; fresh cross-repeat SHA `36/36`. 1440p current and packaged PNGs visually inspected via `ReadMediaFile` (clean, byte-identical current PNG to S1). |
| G5 | PASS | Main `build/windows-msvc` offline builds Debug & Release `rc=0` (`0` warnings); full CTest Release `38/38` first run; Debug first run `37/38` (`Generator.FolderDialogSmoke` known UI dialog visibility timeout flake) then targeted rerun `1/1` and full Debug rerun `38/38` (`rc=0`); native state/lifetime/zero-alloc tests passed. Packages rebuilt separately and all extracted checks PASS (smoke, benchmark smoke/custom/zero-bloom, external consumer, docs links, licenses, forbidden files). |
| G6 | PASS | Rejected S2/S3/S4 code verified absent (only 4 non-`.flybywire` files changed vs `1993eaf`: `StarSplat.vert.hlsl`, `D3D11Renderer.cpp`, `D3D11RendererTests.cpp`, `CHANGELOG.md`; public headers unchanged; `isfinite` count 18, 48B `GpuStarData` fxc stride 48, no CS/compaction tokens). S1 documented in `CHANGELOG.md` and S1–S4 ledgers. Accepted production changes committed/pushed at `9ae9f41` (`HEAD == origin/main`); only audit deliverables left uncommitted per explicit instruction. Quarter-res bloom absent. |

### S1 Onboarding and Phase 0 Disagreement Check (2026-12-26 — Implementation Agent)

- Onboarding complete (read `AGENTS.md`, `README.md`, `ARCHITECTURE_CONTRACT.md`, frozen `GATES.md`, `MILESTONES.md`, `INVESTIGATION_LOG.md`, `PLANNING_WORKSHEET.md`, prior session `AUDIT_REPORT.md` at `.flybywire/finished/2026-12-26_Feature_RenderingOptimizationAB/AUDIT_REPORT.md`, `StarSplat.vert.hlsl`, `StarSplat.pixel.hlsl`, `ShaderLayout.hlsli`, `D3D11Renderer.cpp` pass/topology code, `D3D11RenderStateScope`, and `FlyByWire/versions/v3/CORE_PROTOCOLS.md`).
- Environment cache `.flybywire/knowledge/ENVIRONMENT.md` valid: project root matches `C:\Users\Matt\source\repos\TheStars`, single verify probe `pwd && git status --short --branch` passed; shell `/usr/bin/bash` GNU bash `5.2.37(1)-release (x86_64-pc-msys)`, operator `&&`. Cache not rewritten. Scope dir `.flybywire/active/2026-12-26_Feature_StarSplatOptimizationAB/` read/write access verified (`test -r`/`test -w` OK).
- `HEAD` = `1993eafb5f930ba3b36c513d7a7cae8932992e40` == `origin/main`; production code identical to E7 commit `e4eb31c` (`git diff --name-only e4eb31c..HEAD` contains only `.flybywire/` files). Pins verified: `cmake/dependencies.cmake` commits and `build/windows-msvc/_deps/{imgui-src,nlohmann_json-src}` git `HEAD` = `1ddd7ee13d12cf2663ca175141e38398fab39711` and `55f93686c01528224f448c19128836e7df245f72`, both clean. `GATES.md` SHA-256 at Phase 0 = `a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456`.
- `build/star-splat-ab/` does not exist yet (to be created offline after ruling). Instruction-slot facts verified: `build/windows-msvc/generated/shaders/StarSplat.vert.asm:259` says `// Approximately 177 instruction slots used`; `StarSplat.pixel.asm` says `// Approximately 20 instruction slots used`.
- No code changed and `GATES.md` not edited. Phase 0 items D1–D4 submitted to parent for `ACCEPT`/`REJECT`/`MODIFY` rulings; paused before implementation per mandatory Phase 0 protocol.


### S1 Phase 0 Parent Rulings

| ID | Ruling | Instruction |
|---|---|---|
| S1-D1 | ACCEPT | Use the four-ID strip mapping 0:(0,0), 1:(1,0), 2:(0,1), 3:(1,1), bounds >=4, and TRIANGLESTRIP only for StarSplat; this covers the same two triangles. |
| S1-D2 | ACCEPT | Capture three fresh AMD baseline runs and WARP before S1, and verify fresh pixels against retained E7 references as a cross-check. |
| S1-D3 | ACCEPT | Use isolated candidate builds/tests and temporary install/consumer checks; leave main runtime/packages for final audit and restore any pre-existing test artifacts exactly. |
| S1-D4 | ACCEPT | Record both fxc's approximate instruction-slot summary and raw non-comment assembly statement counts. |

### S1 Experiment — Four-Vertex Triangle Strip — Raw Evidence and ACCEPT Verdict (2026-12-26)

- Baseline commit / `HEAD`: `1993eafb5f930ba3b36c513d7a7cae8932992e40` (unchanged at end; `HEAD` == `origin/main`). No commits, no pushes. Frozen `GATES.md` SHA-256 unchanged (`a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456`). S2 not begun. Quarter-resolution bloom untouched.
- Phase 0 rulings applied: D1 four-ID strip mapping `0:(0,0), 1:(1,0), 2:(0,1), 3:(1,1)`, bounds `>= 4u`, `TRIANGLESTRIP` only in Star pass; D2 3 fresh AMD baseline runs + WARP before S1 plus cross-check vs retained E7 `variant_standard` pixels; D3 isolated builds/tests and temp install/consumer checks with pre-existing test artifacts restored exactly; D4 both fxc approximate instruction slots and raw non-comment assembly statement counts recorded.

**Verdict: ACCEPT** (accepted candidate changes retained uncommitted in working tree per no-commit instruction; parent controls commit per `ARCHITECTURE_CONTRACT.md`).

#### Candidate Files and SHA-256 (`candidate_builds_and_slots.json`)

- Star shader change: `StarSplat.vert.hlsl` bounds `vertexID >= 4u`; UV mapping `u = (vertexID == 1u || vertexID == 3u) ? 1.0f : 0.0f`, `v = (vertexID == 2u || vertexID == 3u) ? 1.0f : 0.0f` -> IDs `0..3` UVs `(0,0),(1,0),(0,1),(1,1)`. All other shader lines unchanged.
- Star pass C++ change (`D3D11Renderer.cpp` StarSplat block only): `IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP)` and `DrawInstanced(4, Impl_->CatalogCount, 0, 0)`. Other three `TRIANGLELIST` sites (composite/Soft passes) unchanged (`git diff` verified). Projection, PSF, rotation, flux, validation, statistics, export code unchanged.
- Test addition: S1 block in `D3D11RendererTests.cpp` main verifying caller `TRIANGLESTRIP` topology restored via `StateSnapshot`/`StatesMatch` and `IAGetPrimitiveTopology`, plus off-axis diagonal star GPU centroid matching `ProjectStar` within `0.08 px`. `CHANGELOG.md` `Unreleased` bullet added.

- `CHANGELOG.md` -> `dd98af2eb3af4adefcd853d0e5661074f78e05bd983bbcf4e86344de9ba8a690` (present and matching on disk after verification)
- `shaders/StarSplat.vert.hlsl` -> `71043a7d44a7f15e91783522dbcfa54bf43025fb88c87f6b0559ba6b73d2aeba` (present and matching on disk after verification)
- `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` -> `a09fe5e886fc786f0ee202c59a0a80462f975338de3ee4f2852b98ce6457b480` (present and matching on disk after verification)
- `tests/Infrastructure.Tests/D3D11RendererTests.cpp` -> `2e8be8ef808565fc5b7747d8041cbf9a045b6f63b8308db9d33a05c78d8d5e7a` (present and matching on disk after verification)

#### Compiled Instruction-Slot and Assembly Statement Counts (Isolated `work/build/generated/shaders/StarSplat.vert.asm`, fxc `/nologo /WX /O3`)

| Metric | Baseline (`1993eaf`) | Candidate (S1) | Delta (candidate - baseline) |
|---|---:|---:|---:|
| Vertex shader fxc `Approximately N instruction slots used` | 177 | 172 | -5 |
| Vertex shader non-comment non-empty lines after `vs_5_0` | 187 | 182 | -5 |
| Vertex shader non-comment lines excluding `dcl_*`/`else`/`endif` | 169 | 164 | -5 |
| Pixel shader fxc approx slots | 20 | 20 | 0 |
| Pixel shader non-comment non-empty lines after `ps_5_0` | 27 | 27 | 0 |

Raw statement counts also match fxc deltas: `-5` on all three vertex-shader statement metrics (`177 -> 172`, `187 -> 182`, `169 -> 164`).

#### Offline Isolated Build Configuration and Baseline Builds (Before S1 Code Changes)

Configure command: `cmake --preset windows-msvc -B build/star-splat-ab/work/build -DFETCHCONTENT_SOURCE_DIR_IMGUI=C:/Users/Matt/source/repos/TheStars/build/windows-msvc/_deps/imgui-src -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=C:/Users/Matt/source/repos/TheStars/build/windows-msvc/_deps/nlohmann_json-src -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` (`rc=0`, wall `3.96s`). Source checkouts left read-only and clean (`depsCleanAndPinned` both true).
Baseline builds: Release `rc=0` wall `79.89s` `warning C` = `0`; Debug `rc=0` wall `52.93s` `warning C` = `0`. Candidate builds after S1 edits: Release `rc=0` wall `8.24s` `warning C` = `0`; Debug `rc=0` wall `10.29s` `warning C` = `0`.
Deps preservation at cleanup: `{"imgui-src": {"headMatchesPin": true, "gitStatusClean": true}, "nlohmann_json-src": {"headMatchesPin": true, "gitStatusClean": true}}`; `CMakeLists.txt` diff `''`.

#### Fresh Baseline Runs (Pre-S1 Code, 36-Scenario Matrix, 20 Warmup / 120 Measured Frames AMD; 2/4 WARP)

Common args: `TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000` with per-run `--driver/--warmup/--frames/--capture-dir/--output-dir` (full exact argv arrays and tool argv lists in `s1_runs_and_tests.json`).

| Run | rc | Wall (s) | Scenarios | `complete` / `referenceGrade` | Stdout (exact) | Isolated APPDATA/CWD entries |
|---|---:|---:|---:|---|---|---|
| `hw_base_1` | 0 | 11.44 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s1\baseline\hardware\repeat_1` | 0/0 |
| `hw_base_2` | 0 | 11.29 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s1\baseline\hardware\repeat_2` | 0/0 |
| `hw_base_3` | 0 | 11.31 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s1\baseline\hardware\repeat_3` | 0/0 |
| `warp_base` | 0 | 69.34 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s1\baseline\warp\timing` | 0/0 |

Candidate run `hw_s1_1`: rc `0`, wall `10.29s`, scenarios `36`, `complete`/`referenceGrade` = `True/False`, APPDATA/CWD = `0/0`, exact stdout `'TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\\Users\\Matt\\source\\repos\\TheStars\\build\\star-splat-ab\\experiments\\s1\\variant\\hardware\\repeat_1'`
Candidate run `hw_s1_2`: rc `0`, wall `10.26s`, scenarios `36`, `complete`/`referenceGrade` = `True/False`, APPDATA/CWD = `0/0`, exact stdout `'TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\\Users\\Matt\\source\\repos\\TheStars\\build\\star-splat-ab\\experiments\\s1\\variant\\hardware\\repeat_2'`
Candidate run `hw_s1_3`: rc `0`, wall `10.20s`, scenarios `36`, `complete`/`referenceGrade` = `True/False`, APPDATA/CWD = `0/0`, exact stdout `'TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\\Users\\Matt\\source\\repos\\TheStars\\build\\star-splat-ab\\experiments\\s1\\variant\\hardware\\repeat_3'`
Candidate run `warp_s1`: rc `0`, wall `63.87s`, scenarios `36`, `complete`/`referenceGrade` = `True/False`, APPDATA/CWD = `0/0`, exact stdout `'TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\\Users\\Matt\\source\\repos\\TheStars\\build\\star-splat-ab\\experiments\\s1\\variant\\warp\\timing'`

- Fresh baseline cross-repeat decompressed `.rgba.zlib` equality (`benchmark_pixels.py pack` deletes raw `.rgba` scratch, so compared packed bundles of repeats 1, 2, 3): `36/36` (r1 vs r2), `36/36` (r1 vs r3). Baseline mean StarSplat across 36 scenarios = `0.332479` ms; mean total GPU = `0.523295` ms.
- Fresh baseline pixels vs retained E7 `variant_standard` bundles cross-check: AMD `36/36` bit-identical, WARP `36/36` bit-identical (compare walls `64.84s` AMD, `64.54s` WARP). Fresh baseline pack walls `28.13s` AMD, `26.03s` WARP; baseline noise wall `0.16s`.
- Candidate cross-repeat raw `.rgba` SHA-256 (computed before `pack`): `36/36` (r1 vs r2), `36/36` (r1 vs r3). Candidate pack walls `26.28s` AMD, `25.30s` WARP; noise wall `0.17s`; compare vs fresh baseline walls `70.39s` AMD and `63.13s` WARP (all `rc=0`).

#### Pixel Comparison (S1 Candidate vs Fresh S1 Baseline, Same Driver)

- AMD: `bitIdenticalCount` = `36/36`, `allBitIdentical` = `True`, `worstMaxAbsDiffByte` = `0`, `worstMeanAbsDiffByte` = `0.0`, `worstRmsByte` = `0.0`.
- WARP: `bitIdenticalCount` = `36/36`, `allBitIdentical` = `True`, `worstMaxAbsDiffByte` = `0`, `worstMeanAbsDiffByte` = `0.0`, `worstRmsByte` = `0.0`.
- Visual inspection via `ReadMediaFile`: baseline `baseline/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B) vs candidate `variant/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B) — identical decoded image content hash, clean starfield and bloom, no missing/half quads. Also inspected candidate WARP `variant/warp/pixels/2560x1440_bundled400k_classic_angular.png` (`120,369` B) — clean star points, no artifacts.

#### Timing A/B Summary vs Fresh S1 Baseline (AMD, 3 Repeats Each, 20 Warmup / 120 Frames)

`gainPct` positive = faster; `gainOverSe` = mean-of-3-run gain divided by SE across 3 process-repeat means. Repeat relSD = `relativeSampleStddev` of `pass:StarSplat.mean` from each side's `noise_summary.json`.

| Group | n | StarSplat gain % mean / med / min / max | StarSplat mean ms base -> var | StarSplat gain/SE min / med / max | StarSplat repeat relSD % med (base -> var) | Total GPU gain % mean / med / min / max | Total GPU mean ms base -> var | CPU submit gain % mean / med | Frame interval gain % mean / med |
|---|---:|---|---|---|---|---|---|---|---|
| All 36 | 36 | +35.6889 / +33.1799 / +32.3388 / +45.3415 | 0.332479 -> 0.221707 | 2.2314 / 1580.7382 / 7728.9667 | 0.0236 -> 0.0228 | +19.1228 / +21.9487 / +4.4814 / +28.7357 | 0.523295 -> 0.410256 | +13.7807 / +15.2683 | +18.4753 / +20.8029 |
| Classic 18 | 18 | +35.3547 / +33.1024 / +32.3388 / +44.3108 | 0.332905 -> 0.222149 | 2.2314 / 782.5472 / 7728.9667 | 0.0440 -> 0.0463 | +20.1380 / +22.7227 / +5.9390 / +28.7357 | 0.487531 -> 0.375251 | +13.4513 / +15.2683 | +19.5799 / +22.3870 |
| SoftHdr 18 | 18 | +36.0231 / +33.1799 / +32.7232 / +45.3415 | 0.332053 -> 0.221265 | 15.8842 / 2507.7669 / 7671.5467 | 0.0168 -> 0.0153 | +18.1076 / +20.2661 / +4.4814 / +27.2873 | 0.559059 -> 0.445260 | +14.1102 / +14.8369 | +17.3708 / +18.9402 |
| proc500k 12 | 12 | +32.9063 / +32.9763 / +32.7232 / +33.0197 | 0.531130 -> 0.356356 | 662.7428 / 3720.1141 / 6706.1935 | 0.0102 -> 0.0172 | +25.0178 / +25.7676 / +19.9148 / +28.7357 | 0.722555 -> 0.544514 | +13.4474 / +13.3257 | +23.1471 / +23.6835 |
| bundled400k 12 | 12 | +33.0585 / +33.1836 / +32.5219 / +33.2266 | 0.422282 -> 0.282686 | 235.0767 / 2319.3752 / 7728.9667 | 0.0179 -> 0.0155 | +23.9766 / +24.8433 / +18.1201 / +28.4809 | 0.614613 -> 0.470480 | +14.9373 / +17.0270 | +22.1092 / +23.0420 |
| proc50k 12 | 12 | +41.1019 / +41.6173 / +32.3388 / +45.3415 | 0.044024 -> 0.026078 | 2.2314 / 166.8693 / 1396.6606 | 0.6996 -> 0.2323 | +8.3742 / +7.5062 / +4.4814 / +15.4168 | 0.232719 -> 0.215772 | +12.9575 / +10.5947 | +10.1697 / +9.7425 |

#### All 36 Per-Scenario A/B Rows (Raw Values Rounded to Shown Decimals; Full Precision in `s1_ab_analysis.json`)

| Scenario ID | StarSplat base ms | StarSplat var ms | StarSplat gain % | StarSplat gain/SE | Total GPU gain % | CPU submit gain % | Frame interval gain % |
|---|---:|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_classic_legacy` | 0.057044 | 0.038597 | +32.3388 | 2.23 | +8.6603 | +7.0707 | +12.7005 |
| `1920x1080_proc50k_classic_angular` | 0.045810 | 0.028303 | +38.2164 | 266.00 | +15.4168 | +8.7292 | +24.5520 |
| `1920x1080_proc50k_softhdr_legacy` | 0.047818 | 0.028430 | +40.5447 | 15.88 | +13.2809 | +2.4274 | +10.3675 |
| `1920x1080_proc50k_softhdr_angular` | 0.045758 | 0.028322 | +38.1051 | 1396.66 | +11.4466 | +8.9661 | +10.5739 |
| `1920x1080_proc500k_classic_legacy` | 0.533406 | 0.358728 | +32.7476 | 662.74 | +28.4494 | -4.0650 | +24.1340 |
| `1920x1080_proc500k_classic_angular` | 0.533403 | 0.358686 | +32.7552 | 2701.03 | +28.7357 | +7.3169 | +26.2627 |
| `1920x1080_proc500k_softhdr_legacy` | 0.533972 | 0.359189 | +32.7325 | 6706.19 | +27.0141 | +14.0734 | +25.1887 |
| `1920x1080_proc500k_softhdr_angular` | 0.533909 | 0.359197 | +32.7232 | 4771.96 | +27.2873 | +11.3817 | +25.2052 |
| `1920x1080_bundled400k_classic_legacy` | 0.424935 | 0.286738 | +32.5219 | 235.08 | +28.1632 | -0.3017 | +24.8587 |
| `1920x1080_bundled400k_classic_angular` | 0.424758 | 0.285231 | +32.8486 | 879.66 | +28.4809 | +1.7846 | +24.0581 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.425235 | 0.285461 | +32.8700 | 4007.34 | +25.7525 | +11.3873 | +23.1394 |
| `1920x1080_bundled400k_softhdr_angular` | 0.425253 | 0.285423 | +32.8816 | 2750.77 | +25.9782 | +15.6004 | +24.9659 |
| `2560x1440_proc50k_classic_legacy` | 0.044682 | 0.025640 | +42.6168 | 34.11 | +9.1155 | +19.7818 | +11.5101 |
| `2560x1440_proc50k_classic_angular` | 0.040881 | 0.022766 | +44.3108 | 36.66 | +9.5317 | +19.3069 | +10.1143 |
| `2560x1440_proc50k_softhdr_legacy` | 0.039471 | 0.021617 | +45.2346 | 55.21 | +5.2887 | +16.6941 | +8.4285 |
| `2560x1440_proc50k_softhdr_angular` | 0.039598 | 0.021643 | +45.3415 | 67.73 | +6.3521 | +21.1300 | +9.3706 |
| `2560x1440_proc500k_classic_legacy` | 0.529980 | 0.355042 | +33.0084 | 1464.21 | +26.8283 | +21.2312 | +25.6846 |
| `2560x1440_proc500k_classic_angular` | 0.529884 | 0.354918 | +33.0197 | 3197.99 | +26.8223 | +15.5614 | +25.3458 |
| `2560x1440_proc500k_softhdr_legacy` | 0.529666 | 0.355010 | +32.9748 | 3820.05 | +24.7129 | +12.5779 | +23.2249 |
| `2560x1440_proc500k_softhdr_angular` | 0.529805 | 0.354959 | +33.0020 | 2082.73 | +24.3854 | +20.3688 | +23.2330 |
| `2560x1440_bundled400k_classic_legacy` | 0.420960 | 0.281089 | +33.2266 | 1697.27 | +26.1691 | +21.7849 | +24.1014 |
| `2560x1440_bundled400k_classic_angular` | 0.420825 | 0.281083 | +33.2067 | 685.43 | +26.2276 | +20.4731 | +23.9445 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.420400 | 0.280873 | +33.1891 | 2264.76 | +23.9341 | +19.7877 | +22.8651 |
| `2560x1440_bundled400k_softhdr_angular` | 0.420466 | 0.280844 | +33.2064 | 875.55 | +23.7484 | +18.4382 | +22.9446 |
| `3840x2160_proc50k_classic_legacy` | 0.041812 | 0.024433 | +41.5650 | 422.89 | +6.1402 | +26.5227 | +8.1671 |
| `3840x2160_proc50k_classic_angular` | 0.041822 | 0.024397 | +41.6641 | 493.96 | +5.9390 | +12.2234 | +6.3781 |
| `3840x2160_proc50k_softhdr_legacy` | 0.041803 | 0.024365 | +41.7142 | 393.35 | +4.4814 | +7.9537 | +4.5751 |
| `3840x2160_proc50k_softhdr_angular` | 0.041790 | 0.024418 | +41.5705 | 954.06 | +4.8370 | +4.6846 | +5.2990 |
| `3840x2160_proc500k_classic_legacy` | 0.529878 | 0.355136 | +32.9778 | 3620.18 | +22.8180 | +12.3283 | +20.7763 |
| `3840x2160_proc500k_classic_angular` | 0.529885 | 0.355184 | +32.9695 | 6172.55 | +22.6274 | +16.1367 | +20.8294 |
| `3840x2160_proc500k_softhdr_legacy` | 0.529882 | 0.355097 | +32.9857 | 4660.73 | +20.6174 | +24.0075 | +19.2782 |
| `3840x2160_proc500k_softhdr_angular` | 0.529887 | 0.355132 | +32.9797 | 6126.70 | +19.9148 | +10.4503 | +18.6023 |
| `3840x2160_bundled400k_classic_legacy` | 0.421100 | 0.281357 | +33.1852 | 7728.97 | +21.2699 | +14.9752 | +18.7360 |
| `3840x2160_bundled400k_classic_angular` | 0.421218 | 0.281350 | +33.2056 | 2373.99 | +21.0896 | +21.2635 | +20.2846 |
| `3840x2160_bundled400k_softhdr_legacy` | 0.421093 | 0.281383 | +33.1778 | 7671.55 | +18.1201 | +17.7930 | +17.4876 |
| `3840x2160_bundled400k_softhdr_angular` | 0.421143 | 0.281400 | +33.1819 | 3773.96 | +18.7854 | +16.2610 | +17.9249 |

#### Tests and Adjacent Verification (Candidate)

- Focused CTest 12 suites (GpuTimer/Renderer/State/NativeSafety/Resource/Cubemap/BenchmarkRunner/Export/CLI.TheStarsBenchmark/CLI.TheStarsGenerate/`Generator.ShellSmoke`/`Generator.Version`):
  - Release: `rc=0`, wall `56.43s`, `100% tests passed, 0 tests failed out of 12`, `Total Test time (real) =  56.37 sec`.
  - Debug: `rc=0`, wall `154.19s`, `100% tests passed, 0 tests failed out of 12`, `Total Test time (real) = 154.15 sec`.
- Full CTest Debug: `rc=0`, wall `218.68s`, `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) = 218.63 sec`.
- Full CTest Release initial run: `rc=8`, wall `154.78s`, `97% tests passed, 1 tests failed out of 38`, failing test `3 - Generator.FolderDialogSmoke (Failed)` with exact verbatim log line (read from `s1_full_Release.log` before scratch log cleanup; summary tail saved in `candidate_ctest_results.json`): `FolderDialogSmoke FAILED: visible folder dialog check failed: {"entry": "export", "click_xy": [1269, 163], "visible_dialog_count": 0, "time_to_visible_ms": 2526.47, "native_snapshot_at_1p2s": [], "native_hash32770_details_at_failure": []}` and `Required regular expression not found. Regex=[FolderDialogSmoke passed`. All rendering/timer/native/benchmark/export/CLI tests passed in that run.
- Isolated single rerun of `Generator.FolderDialogSmoke` (Release): `rc=0`, wall `8.15s`, `100% tests passed, 0 tests failed out of 1`, `Total Test time (real) =   7.97 sec`.
- Full Release CTest rerun (all 38): `rc=0`, wall `147.88s`, `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) = 146.69 sec` (`release_ctest_rerun.json`).
- Direct `D3D11RendererTests.exe` runs (isolated APPDATA/CWD): Release `rc=0` lines `D3D11RendererTests: checks=456 failures=0`; Debug `rc=0` lines `D3D11RendererTests: checks=456 failures=0`.
- `python -B tests/Python.Tests/test_doc_audit.py`: `rc=0` (`Ran 9 tests ... OK`, 9/9).
- Adjacent checks (`adjacent_checks.json`): install `rc=0` (`0.52s`); consumer cfg/build/run `rc=[0, 0, 0]` (walls `[5.95, 7.57, 0.66]` s), exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, consumer CWD files `[]`; `--version` `rc=0` stdout `'TheStars Generator 0.1.0\n'`; `--smoke` `rc=0` exact stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`; uses temp-install `RealSky.bin` = `True`; isolated APPDATA entries = `0`; cwd0 entries = `0`. Smoke metrics subset: `{"rotationFrameUploadsAdded": 0, "tempExportUploads": 1, "exportRestoreUploads": 1, "requestedMismatchBytes": 0, "bakedMismatchBytes": 122278, "rendererRestoredBitExact": 1, "postExportFrameWithoutReupload": 1}`.

#### Preservation, Cleanup, and Retained Paths

- `HEAD` = `1993eafb5f930ba3b36c513d7a7cae8932992e40` (no commits/pushes); `GATES.md` sha256 `a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456` (`gatesShaUnchanged` = `True`). Candidate 4 files retained uncommitted with exact SHAs (`candidateSourceShaMismatches` = `[]`). `CMakeLists.txt` diff `''`.
- Protected manifest `5600` files (all `build/` files outside `build/star-splat-ab`, plus session `GATES.md`) verified `0` sha256/size/`mtime_ns` mismatches after C28 byte+`mtime_ns` restore from pre-S1 backup and after scratch cleanup (`protectedMismatchesAfterCleanup` = `0`, `mtimesRestoredAfterFinalCheck` = `0`). Main `build/windows-msvc` and prior `optimization-ab` baseline/experiment/audit/final-package artifacts untouched.
- Real APPDATA exact (`appDataMismatches` = `0`, listing exact `True` — only `session.json`/`settings.json` with original sha/size/mtime); `Documents/TheStars` absent (`False`).
- Cleanup: `build/star-splat-ab/work/` children = `['build']` (isolated build tree kept with accepted candidate Release/Debug builds); removed `5` temporary entries (raw `.rgba` capture dirs, packed scratch bundles, install prefix, consumer/smoke dirs, isolated APPDATA/CWD dirs, logs/scratch manifests/backups/scripts). `__pycache__` removed `3`, remaining repo-wide = `0`. Temp cleanup scripts in `build/` deleted.

Retained S1 evidence under `build/star-splat-ab/experiments/s1/` (`339` files, `69,157,194` bytes = `69.157` MB):
- `experiments/s1/candidate_builds_and_slots.json` — `1,166` bytes
- `experiments/s1/candidate_ctest_results.json` — `13,110` bytes
- `experiments/s1/cleanup_and_preservation.json` — `1,334` bytes
- `experiments/s1/release_ctest_rerun.json` — `5,537` bytes
- `experiments/s1/adjacent_checks.json` — `927` bytes
- `experiments/s1/s1_ab_analysis.json` — `89,252` bytes
- `experiments/s1/s1_candidate_runs_and_tools.json` — `9,063` bytes
- `experiments/s1/s1_runs_and_tests.json` — `44,400` bytes
- `baseline/` — fresh pre-S1 AMD `hardware/repeat_{1,2,3}/` reports, `hardware/pixels/` (36 PNG + 36 `.rgba.zlib` + manifest), `hardware/noise_summary.json`, WARP `warp/timing/` and `warp/pixels/`, `pixel_comparison_fresh_{amd,warp}_vs_e7_standard.json`, `baseline_meta.json`.
- `variant/` — S1 AMD `hardware/repeat_{1,2,3}/`, `hardware/pixels/`, `hardware/noise_summary.json`, WARP `warp/timing/` and `warp/pixels/`, `pixel_comparison_amd_vs_s1_baseline.json`, `pixel_comparison_warp_vs_s1_baseline.json`.

### S2 Experiment — Reduce Redundant Hot-Shader Validation — Raw Evidence and REVERT Verdict (2026-12-26)

- S2 baseline: accepted S1 committed at `a44a1ec8fd7d07d8580e3c166cb0cccb5af0f5c5` (`HEAD` unchanged throughout and at end). No commits, no pushes. Frozen `GATES.md` SHA-256 unchanged (`a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456`). S3 not begun.

**Verdict: REVERT** — neutral GPU pass/frame timing in 5-pair interleaved A/B (StarSplat mean gain `+0.1582%` / median `+0.0369%`; total GPU mean gain `+0.0402%`) despite large instruction-slot reduction (`172 -> 85` fxc approx VS slots). Candidate was behaviorally/pixel exact (all 36 AMD and WARP RGBA8 outputs `36/36` bit-identical to S1 baseline; cross-binary extreme-input parity exact on AMD and WARP), and reverted via `git restore --source=HEAD --` of 4 candidate files to `a44a1ec` with post-revert full CTest and adjacent checks passing. Rule applied: prompt "Revert if neutral or unsafe".

#### Candidate Implemented (Measured Before Revert; Now Absent From Working Tree)

- Only production code file changed in candidate: `shaders/StarSplat.vert.hlsl` (S1 strip 4-vertex layout/topology kept unchanged). Retained instance/vertex bounds `instanceID >= CatalogCount || vertexID >= 4u`, `CulledVertexOutput()`, `RotateCatalogDirection`, `ComputeSigmaPixels()` clamp/fallback, projection `ndcX/ndcY/centerPx`, corner mapping, and `StarSplat.pixel.hlsl` final finite guard untouched.
- Removed redundant per-vertex checks guaranteed by CPU validators: CB uniform finite block (`VerticalFovRadians`, `AspectRatio`, `TargetSize`, `Exposure` — covered by `ValidateCameraForRender` `D3D11Renderer.cpp:258-276` and `ValidateSettingsForRender` `:279-302` plus nonzero `target` dimension checks), star record `isfinite` block (`Direction`/`ApparentMagnitude`/`Color` — covered by `CatalogValidator` in `SetCatalog` `CatalogValidator.cpp:116-126,152-157`), rotated-direction finite check, `viewX/viewY/viewZ` `isfinite` terms, `tanHalfFovY` finite/positive check, and `flux`/`colorFlux` `isfinite` check.
- Behind-camera check changed to negated range `if (!(viewZ > kBehindCameraLimitZ))` (catches NaN `viewZ`); screen-bounds check changed to negated range `if (!(centerPx.x >= -halfExtentPx && centerPx.x <= TargetSize.x + halfExtentPx) || !(centerPx.y >= -halfExtentPx && centerPx.y <= TargetSize.y + halfExtentPx))` (catches NaN and ±Inf centers as well as out-of-bounds). Extreme finite magnitude/color overflow handled to zero by retained pixel shader `isfinite` guard.
- Candidate also carried test/docs additions (all 4 reverted): `tests/Infrastructure.Tests/D3D11RendererTests.cpp` S2 block, `CHANGELOG.md` S2 bullet, `docs/INTEGRATION.md` updated projection line ref and validation note.
- Candidate file SHA-256 (`s2_candidate_files.json`):
- `CHANGELOG.md` -> `f7078f6d12019c3d98efd8d1b3065e374ed614678baf0fca6efc007284f6a835`
- `docs/INTEGRATION.md` -> `2479be8cb63bce900e0ecf04fd5b73e05950f5fa007900d43ab34279f872a19f`
- `shaders/StarSplat.vert.hlsl` -> `92c120e3137b60ec76a2731464123588d6c29bbfd742cd508650af973ca9dd59`
- `tests/Infrastructure.Tests/D3D11RendererTests.cpp` -> `571073f91330d16183e3a2d74ecd8a2c8e3cf2d0a6dc901bfc816a748b9844a0`
- Post-revert tracked source/test/docs diff: `git diff --name-only` = `''` (empty), `HEAD` = `a44a1ec8fd7d07d8580e3c166cb0cccb5af0f5c5`.

#### Compiled Instruction Slots and Assembly Review (`assembly_review.json`)

| Metric | S1 baseline (`a44a1ec`) | S2 candidate (before revert) | Delta (cand - base) | Post-revert restored | Post-revert == S1 baseline |
|---|---:|---:|---:|---:|---|
| VS fxc approx instruction slots | 172 | 85 | -87 | 172 | True |
| VS non-comment non-empty lines after `vs_5_0` | 182 | 95 | -87 | 182 | True |
| VS non-comment lines excl `dcl_*`/`else`/`endif` | 164 | 82 | -82 | 164 | True |
| PS fxc approx slots (unchanged) | 20 | 20 | 0 | 20 | — |

Independent direct `fxc /nologo /WX /O3 /T vs_5_0 /E main /I shaders /Fc` compile of `git show a44a1ec:shaders/StarSplat.vert.hlsl` gave fxc slots `172` and non-dcl instruction lines `164` (matches isolated CMake baseline `172`/`164`); candidate CMake `.asm` gave `85` and `82` (`slotsDelta = -87`, `instrLinesDelta = -82`). Full asm listings retained in `StarSplat.vert.baseline_s1_a44a1ec.asm` and `StarSplat.vert.candidate_s2.asm`.

Largest opcode-count deltas (candidate minus baseline, non-dcl instruction lines from `assembly_review.json`):

| Opcode | Baseline count | Candidate count | Delta |
|---|---:|---:|---:|
| `and` | 22 | 3 | -19 |
| `or` | 22 | 3 | -19 |
| `mov` | 27 | 11 | -16 |
| `ieq` | 11 | 2 | -9 |
| `ret` | 9 | 4 | -5 |
| `ine` | 4 | 0 | -4 |
| `if_nz` | 7 | 3 | -4 |
| `lt` | 2 | 0 | -2 |
| `not` | 3 | 1 | -2 |
| `mul` | 17 | 16 | -1 |
| `if_z` | 1 | 0 | -1 |
| `uge` | 2 | 2 | 0 |
| `movc` | 2 | 2 | 0 |
| `exp` | 2 | 2 | 0 |
| `div` | 5 | 5 | 0 |
| `ld_structured_indexable(structured_buffer,` | 2 | 2 | 0 |
| `ge` | 3 | 3 | 0 |
| `mad` | 13 | 13 | 0 |

(These counts confirm removal of comparison/branch boolean instructions associated with per-vertex finite guards; projection/flux/PSF opcodes remain and neutral GPU time shows the pass was not limited by these removed instructions.)

#### Runs (36-Scenario Matrix, 20 Warmup / 120 AMD; 2/4 WARP; Isolated APPDATA/CWD with 0 Files Created)

| Run set | Run | rc | Wall (s) | Scenarios | `complete` / `referenceGrade` | Exact stdout |
|---|---|---:|---:|---:|---|---|
| Fresh S1 baseline (pre-S2 code) | `hw_s2base_1` | 0 | 14.85 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\baseline\hardware\repeat_1` |
| Fresh S1 baseline (pre-S2 code) | `hw_s2base_2` | 0 | 11.01 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\baseline\hardware\repeat_2` |
| Fresh S1 baseline (pre-S2 code) | `hw_s2base_3` | 0 | 10.63 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\baseline\hardware\repeat_3` |
| Fresh S1 baseline WARP | `warp_s2base` | 0 | 68.79 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\baseline\warp\timing` |
| S2 candidate | `hw_s2_1` | 0 | 14.18 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\variant\hardware\repeat_1` |
| S2 candidate | `hw_s2_2` | 0 | 12.06 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\variant\hardware\repeat_2` |
| S2 candidate | `hw_s2_3` | 0 | 11.75 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\variant\hardware\repeat_3` |
| S2 candidate | `warp_s2` | 0 | 60.39 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s2\variant\warp\timing` |

Cross-repeat raw `.rgba` SHA-256: baseline `36/36` (r1 vs r2) and `36/36` (r1 vs r3); candidate `36/36` and `36/36`. Fresh S1 baseline pixels vs retained S1 `variant` bundles cross-check: AMD `36/36` bit-identical, WARP `36/36` bit-identical. Note baseline `hw_s2base_1` run wall `14.85s` vs `11.01s`/`10.63s` and elevated per-repeat total GPU mean (per-repeat total GPU means below).

#### Timing A/B Tables (Non-Interleaved vs Fresh Baseline, vs Retained S1, and 5-Pair Interleaved A/B)

Non-interleaved summary from `s2_ab_analysis.json` (S2 candidate vs fresh S1 baseline; baseline run-level variance shown in per-repeat values inside `s2_ab_analysis.json`):

| Group | n | StarSplat gain % mean / med / min / max | StarSplat mean ms base -> var | Total GPU gain % mean / med / min / max | CPU submit gain % mean / med | Frame interval gain % mean / med |
|---|---:|---|---|---|---|---|
| All 36 | 36 | +5.7457 / +1.9599 / -19.0940 / +20.2087 | 0.234330 -> 0.221833 | +18.2300 / +20.4682 / -12.7877 / +31.3737 | +11.7312 / +14.2562 | +29.8896 / +26.6132 |
| Classic 18 | 18 | +7.1072 / +7.5338 / -19.0940 / +18.2706 | 0.244263 -> 0.222328 | +16.5568 / +21.0736 / -12.7877 / +31.3737 | +14.0003 / +16.5700 | +32.9489 / +29.1520 |
| SoftHdr 18 | 18 | +4.3843 / +0.3811 / -0.0885 / +20.2087 | 0.224397 -> 0.221339 | +19.9032 / +20.4682 / +6.4631 / +29.9585 | +9.4622 / +10.9402 | +26.8302 / +25.1506 |
| proc500k 12 | 12 | +4.8705 / +1.9599 / +0.0962 / +15.1792 | 0.376103 -> 0.356424 | +19.5754 / +21.0736 / +6.4631 / +31.3737 | +12.7605 / +14.3234 | +27.5016 / +23.7482 |
| proc50k 12 | 12 | +7.5767 / +8.5786 / -19.0940 / +20.2087 | 0.028616 -> 0.026419 | +13.2073 / +16.1419 / -12.7877 / +29.1060 | +14.0956 / +16.2710 | +29.0975 / +26.1123 |

Per-repeat mean-of-36 StarSplat pass ms for baseline repeats 1,2,3 = `[0.225193, 0.240787, 0.237011]` ms vs retained S1 baseline repeats `[0.221647, 0.221529, 0.221943]` ms vs S2 candidate repeats `[0.221599, 0.221907, 0.221994]` ms. Direct non-interleaved S2 vs retained S1 StarSplat gainPct mean/min/max = `[-0.3296, -8.7908, 0.2518]` (total GPU mean `+0.1747%`).

Authoritative **5-pair interleaved A/B** (`paired_interleaved_ab.json`): S1 `a44a1ec` `TheStarsBenchmark.exe` and S2 candidate `TheStarsBenchmark.exe` built side-by-side and run alternating `S1, S2` across 5 pairs sequentially on idle GPU (no capture-dir, `--catalog-dir` explicit, isolated APPDATA/CWD `0` files; all 10 runs `rc=0`, `complete=True`, `referenceGrade=False`, walls `7.35–7.48s`). Per-scenario `s1MeanMs`/`s2MeanMs` are means of the 5 runs of each side; `meanOfRunMeansGainPct` is mean of per-scenario `(s1Mean - s2Mean)/s1Mean`.

| Group | StarSplat gain % mean / med / min / max | StarSplat mean ms S1 -> S2 | StarSplat paired diff/SE mean / min / max | Total GPU gain % mean / med / min / max | Total GPU mean ms S1 -> S2 | CPU submit gain % mean | Frame interval gain % mean |
|---|---|---|---|---|---|---|---|
| All 36 | +0.1582 / +0.0369 / -0.1617 / +2.3521 | 0.221886 -> 0.221772 | 3.1204 / -2.2444 / 19.7947 | +0.0402 / +0.0340 / -0.5769 / +0.8199 | 0.410406 -> 0.410495 | -1.0022 | +0.3077 |
| Classic 18 | +0.2584 / +0.0325 / -0.1418 / +2.3521 | 0.222517 -> 0.222390 | 2.3330 / -1.2063 / 11.7402 | +0.0531 / +0.0553 / -0.5769 / +0.8199 | 0.375965 -> 0.376081 | -1.7432 | +0.5334 |
| SoftHdr 18 | +0.0580 / +0.0403 / -0.1617 / +0.5925 | 0.221256 -> 0.221155 | 3.9079 / -2.2444 / 19.7947 | +0.0273 / +0.0152 / -0.4418 / +0.6123 | 0.444848 -> 0.444909 | -0.2611 | +0.0821 |
| proc500k 12 | +0.0367 / +0.0379 / +0.0102 / +0.0536 | 0.356317 -> 0.356186 | 6.5173 / 0.9335 / 19.7947 | +0.0523 / +0.1088 / -0.4418 / +0.2379 | 0.543305 -> 0.543061 | -1.1115 | +0.1151 |
| bundled400k 12 | +0.0356 / +0.0384 / -0.0185 / +0.0943 | 0.282627 -> 0.282526 | 2.9679 / -0.8103 / 7.8412 | -0.1464 / -0.1293 / -0.5769 / +0.3542 | 0.470172 -> 0.470902 | -1.0888 | -0.2679 |
| proc50k 12 | +0.4024 / -0.0158 / -0.1617 / +2.3521 | 0.026715 -> 0.026605 | -0.1239 / -2.2444 / 1.8618 | +0.2147 / +0.1514 / -0.2685 / +0.8199 | 0.217742 -> 0.217522 | -0.8062 | +1.0760 |

All 10 paired run walls/stdout in `paired_interleaved_ab.json` (`runs`): walls = `[7.48, 7.41, 7.42, 7.4, 7.35, 7.41, 7.38, 7.36, 7.4, 7.45]` s.

#### Pixel Results (36-Scenario Same-Driver RGBA8 vs Fresh S1 Baseline) and Extreme-Input Parity

- AMD: `bitIdenticalCount` = `36/36`, `allBitIdentical` = `True`, `worstMaxAbsDiffByte` = `0`, `worstMeanAbsDiffByte` = `0.0`, `worstRmsByte` = `0.0`.
- WARP: `bitIdenticalCount` = `36/36`, `allBitIdentical` = `True`, `worstMaxAbsDiffByte` = `0`, `worstMeanAbsDiffByte` = `0.0`, `worstRmsByte` = `0.0`.
- Visual inspection (`ReadMediaFile`): candidate `variant/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B, identical decoded hash to baseline `460,825` B image) and candidate WARP `variant/warp/pixels/2560x1440_proc50k_softhdr_angular.png` (`78,886` B) — clean starfield/bloom, no missing/half quads, no artifacts.

Cross-binary `ExtremeParity` harness (source retained in `extreme_parity_harness.cpp`, run on hardware AMD and WARP before revert; candidate exes run after S2 build, baseline exes before S2 build):
- Hardware: `casesExactMatch` = `True`, `invalidChecksExactMatch` = `True` (`caseCount` = `12`, `invalidCheckCount` = `6`).
- WARP: `casesExactMatch` = `True`, `invalidChecksExactMatch` = `True` (`caseCount` = `12`, `invalidCheckCount` = `6`).

| Hardware case | Result string (`FNV64hash:nonRefPix=count` or error tag) |
|---|---|
| `normal_rotated` | `SETCAT_ERROR` |
| `mag_neg_1000_overflow` | `SETCAT_ERROR` |
| `mag_pos_1e30_underflow` | `SETCAT_ERROR` |
| `mag_neg_3p4e38_near_flt_max` | `SETCAT_ERROR` |
| `color_extreme_3e38` | `0x48f3f0f645722325:nonRefPix=0` |
| `fov_tiny_1e-4` | `SETCAT_ERROR` |
| `fov_max_below_pi_double` | `SETCAT_ERROR` |
| `exposure_min_bound_-2` | `SETCAT_ERROR` |
| `exposure_max_bound_8` | `SETCAT_ERROR` |
| `rotation_360_bound` | `0xaa8bbcf14a78d335:nonRefPix=96` |
| `rotation_near_bounds` | `SETCAT_ERROR` |
| `behind_and_offscreen_cull` | `SETCAT_ERROR` |

Invalid checks (hardware list; WARP identical per `invalidChecksExactMatch`): `["setcat_nan_mag_rejected=1,code=2", "setcat_inf_mag_rejected=1", "setcat_nan_dir_rejected=1", "invalid_render_rejected_stats_frame_seq_unchanged=1", "invalid_render_topology_restored=1", "post_invalid_valid_render_hash=0xaa8bbcf14a78d335:nonRefPix=96"]`

#### Candidate Tests Run and Reverted Outcome

- Candidate `candidate_test_attempts.json` raw summary: focused Release `rc` / `11-12` summary lines `['92% tests passed, 1 tests failed out of 12', 'Total Test time (real) =  96.76 sec', 'The following tests FAILED:', '\t 17 - Infrastructure.D3D11RendererTests (Failed)']`; focused Debug summary `['92% tests passed, 1 tests failed out of 12', 'Total Test time (real) = 191.13 sec', 'The following tests FAILED:', '\t 17 - Infrastructure.D3D11RendererTests (Failed)']`; full Debug summary `['97% tests passed, 1 tests failed out of 38', 'Total Test time (real) = 302.31 sec', 'The following tests FAILED:', '\t 17 - Infrastructure.D3D11RendererTests (Failed)']`; full Release log present `False`.
- Verbatim `FAIL:` line in candidate logs: `['FAIL: S2 overflow/underflow extreme stars add zero pixels (pixel-identical to normal-only render)']` (count = `1`).
- Explanation recorded raw: the new S2 test block grouped a finite `3.4e38` color star (which has finite `flux=1` and draws bright finite pixels where `contribution` is finite in both S1 and S2) together with overflow/underflow magnitude stars and asserted pixel-identical output to normal-only. All pre-existing tests passed; cross-binary `ExtremeParity` separately proved S1 and S2 bit-identical on all 12 isolated extreme cases and invalid inputs. Candidate full Release and candidate adjacent checks were interrupted/stopped by agent during redundant `FolderDialogSmoke` retry loops once candidate was already decided REVERT for neutral timing (recorded in `candidate_test_attempts.json`).

Post-revert verification (`post_revert_verification.json`, clean `a44a1ec` S1 tree):
- Builds: Release `rc=0` wall `41.06s` (`warning C` = `0`), Debug `rc=0` wall `18.96s` (`warning C` = `0`). Reverted slots equal S1 baseline = `True`.
- Full CTest Debug: `rc=0` wall `200.67s` lines `['100% tests passed, 0 tests failed out of 38', 'Total Test time (real) = 200.64 sec']`. Full CTest Release: `rc=0` wall `92.17s` lines `['100% tests passed, 0 tests failed out of 38', 'Total Test time (real) =  92.14 sec']`.
- Post-revert adjacent checks: install `rc=0`; consumer cfg/build/run `rc=[0, 0, 0]` exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'` stderr `''`; `--version` `[0, 'TheStars Generator 0.1.0\n']`; `--smoke` `rc=0` exact stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`, uses install `RealSky.bin` = `True`, isolated APPDATA entries `0`; `docAudit rc=0`.

#### Preservation, Cleanup, and Retained Paths

- Protected manifest `5939` files (all `build/` files outside `work` — including retained S1 `experiments/s1/` evidence and prior `optimization-ab`/`windows-msvc` artifacts — plus frozen `GATES.md`) verified `0` sha256/size/`mtime_ns` mismatches after C28 byte/`mtime_ns` restore and after cleanup (`protectedMismatchesAfterCleanup` = `0`).
- `HEAD` = `a44a1ec8fd7d07d8580e3c166cb0cccb5af0f5c5`, `git diff --name-only` = `''` (no tracked source/test/doc changes left from S2). `GATES.md` sha256 `a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456` unchanged. Real APPDATA exact (`appDataMismatches` = `0`, listing exact `True`); `Documents/TheStars` absent (`False`); `_deps` pins & clean status `{'imgui-src': {'headMatchesPin': True, 'gitStatusClean': True}, 'nlohmann_json-src': {'headMatchesPin': True, 'gitStatusClean': True}}`.
- Cleanup: `build/star-splat-ab/work/` children = `['build']` (isolated build tree kept at clean reverted S1 baseline `a44a1ec` for S3); removed `10` temporary entries (harness source/temp target already removed from `CMakeLists.txt`, orphan harness exe deleted, raw captures, paired run dirs, install/consumer/smoke dirs, scratch scripts/logs/manifests/backups, temp paired exe). `__pycache__` remaining repo-wide = `0`. Top-level temp scripts deleted.

Retained S2 evidence under `build/star-splat-ab/experiments/s2/` (`349` files, `69,278,835` bytes = `69.279` MB):
- `experiments/s2/assembly_review.json` — `1,239` bytes
- `experiments/s2/StarSplat.vert.baseline_s1_a44a1ec.asm` — `8,189` bytes
- `experiments/s2/StarSplat.vert.candidate_s2.asm` — `5,697` bytes
- `experiments/s2/candidate_builds_and_slots.json` — `1,565` bytes
- `experiments/s2/candidate_test_attempts.json` — `2,136` bytes
- `experiments/s2/cleanup_and_preservation.json` — `1,231` bytes
- `experiments/s2/extreme_baseline_hardware.json` — `1,043` bytes
- `experiments/s2/extreme_baseline_warp.json` — `1,039` bytes
- `experiments/s2/extreme_candidate_hardware.json` — `1,043` bytes
- `experiments/s2/extreme_candidate_warp.json` — `1,039` bytes
- `experiments/s2/extreme_parity_harness.cpp` — `11,691` bytes
- `experiments/s2/extreme_parity_summary.json` — `380` bytes
- `experiments/s2/paired_interleaved_ab.json` — `130,065` bytes
- `experiments/s2/post_revert_verification.json` — `9,847` bytes
- `experiments/s2/s2_ab_analysis.json` — `89,213` bytes
- `experiments/s2/s2_candidate_files.json` — `787` bytes
- `experiments/s2/s2_candidate_runs_and_tools.json` — `9,082` bytes
- `experiments/s2/s2_evidence_index.json` — `24,961` bytes
- `baseline/` — fresh S1 AMD `hardware/repeat_{1,2,3}/` reports, `hardware/pixels/`, `hardware/noise_summary.json`, WARP `warp/timing/` and `warp/pixels/`, fresh-vs-retained-S1 pixel compare JSONs, `baseline_meta.json`.
- `variant/` — S2 candidate AMD `hardware/repeat_{1,2,3}/`, `hardware/pixels/`, `hardware/noise_summary.json`, WARP `warp/timing/` and `warp/pixels/`, pixel compare JSONs vs S1 baseline.

### S3 Experiment — Packed GPU Star Records — Raw Evidence and REVERT Verdict (2026-12-26)

- S3 baseline: `HEAD` = `9a37e3324098a05e33b138b9ac5f3d2f63fa0925` (accepted S1 with S2 reverted). No commits, no pushes. Frozen `GATES.md` SHA-256 unchanged (`a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456`). S4 not begun.

**Verdict: REVERT** — candidate implemented, measured (render A/B, interleaved upload A/B, pixel comparisons, full tests, consumer/smoke), then reverted via `git restore --source=HEAD --` of all 5 candidate files to `9a37e33`. Grounds: render GPU timing neutral/noise (`StarSplat` mean gain `-2.9252%` / median `-0.0787%`, `gain/SE` median `-3.6817`; total GPU mean `+0.0352%` / median `-0.3585%`) and interleaved upload mean reductions (`2.79%` / `1.12%` / `1.37%`) within noise (`paired t` `1.078` / `1.119` / `1.197`, run-mean ranges overlap). Candidate behavior/output was exact (pixels `36/36` bit-identical on AMD & WARP, 28-byte stride verified by D3D11 `GetDesc` and fxc asm, all candidate CTest `38/38` both and adjacent checks passed). Rule applied: prompt "Revert if neutral or unsafe". Post-revert clean `9a37e33` full CTest `38/38` Debug & Release and doc audit pass.

#### Candidate Files and SHA-256 (Reverted; Recorded in `s3_candidate_files.json`)

- Internal `GpuStarData` (`D3D11Renderer.cpp`) reduced to `Direction[3]`, `ApparentMagnitude`, `Color[3]` with `static_assert(sizeof == 28)`, `alignof == 4`, offsets `0/12/16`. `SetCatalog` loop fills only those 3 fields; `candidateCatalog` copy, `CatalogValidator` validation, `StoredCatalog`, `CatalogRotation`, SRV creation, and `sizeof(GpuStarData)` stride parameter unchanged in code structure. HLSL `StarData` (`ShaderLayout.hlsli`) reduced to `float3 Direction; float ApparentMagnitude; float3 Color;` with explicit byte-offset comment table (0/12/16, stride 28). Note: HLSL `packoffset` applies only to `cbuffer` members, so HLSL struct offsets are fixed by 4-byte scalar sequence and verified directly from fxc `.asm` `Offset:`/`Size:` reflection lines (below). `StarSplat.vert.hlsl` and `StarSplat.pixel.hlsl` bodies unchanged.
- Candidate also updated `D3D11RendererTests.cpp` (layout/descriptor/unused-field/odd-count/state tests — all passed), `CHANGELOG.md` (S3 bullet), `docs/INTEGRATION.md` (`SetCatalog` stride description). Public signatures and `StarRecord` on-disk/CPU layout unchanged (`docs/CATALOGS.md` 48-byte STRC disk record untouched).
- `CHANGELOG.md` -> `ff0430f732b3a8ec0b8784858ca432eab74775ed7b67fcc0f71880c04e13075c`
- `docs/INTEGRATION.md` -> `36c91e128bc5a530ab0ce0a4cb5b633ba8bfa074c24b8c6ef648467b00909af1`
- `shaders/ShaderLayout.hlsli` -> `c235198609ce332c52a73f94b416f050fac7408ac0a1cc874775c2a713c59a86`
- `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` -> `19257133869862d61a8eae23bfa9b4fe0da721a70b780a809e0b8f99261d2d38`
- `tests/Infrastructure.Tests/D3D11RendererTests.cpp` -> `7f88856a54867c81d33e8d9b6a4ab0f35b2c6d0184f2877b15318423f2f8fb63`

#### Record Sizes, Field Offsets, Structured-Buffer Sizes, and Assembly/Instruction Changes

- Baseline C++ `sizeof` = 48 (`static_assert`), fxc asm `$Element` `Size:` = `48`, fxc asm member offsets = `[['SourceId', '0'], ['DistancePc', '4'], ['SpectralType', '8'], ['Flags', '12'], ['Direction', '16'], ['ApparentMagnitude', '28'], ['Color', '32'], ['TemperatureK', '44']]`.
- Candidate C++ `static_assert` (`sizeof` = 28, `alignof` = 4, `Direction` = 0, `ApparentMagnitude` = 12, `Color` = 16), fxc asm `$Element` `Size:` = `28`, fxc asm member offsets = `[['Direction', '0'], ['ApparentMagnitude', '12'], ['Color', '16']]` (`candidateSizeAndOffsetsVerified` = `True`). Post-revert restored asm element size = `48`, fxc slots = `172` (`revertedLayoutMatchesBaseline48` = `True`).

| Metric | Baseline | Candidate | Delta |
|---|---:|---:|---:|
| VS fxc approx instruction slots | 172 | 172 | 0 |
| VS non-comment lines after `vs_5_0` | 182 | 182 | 0 |
| VS non-comment lines excl `dcl_*`/`else`/`endif` | 164 | 164 | 0 |
| PS fxc approx instruction slots | 20 | 20 | 0 |

- Instruction count unchanged (`172` slots / `164` non-dcl instruction lines on both): only `StarSplat.vert.hlsl` structured-buffer load offsets/stride changed (`StarSplat.vert.hlsl` source text unchanged). Retained baseline and candidate asm listings: `StarSplat.vert.baseline_48B.asm` and `StarSplat.vert.candidate_s3_28B.asm`.

Structured-buffer byte sizes (`ByteWidth = stride * count`) and D3D11 `GetDesc`/SRV probe strings on candidate stride 28 (`probesOk` = `True` on all upload runs):

| Catalog | Stars | Baseline stride (bytes) | Baseline ByteWidth (bytes) | Candidate stride (bytes) | Candidate ByteWidth (bytes) |
|---|---:|---:|---:|---:|---:|
| `proc50k` | 50000 | 48 | 2400000 | 28 | 1400000 |
| `bundled400k` | 400000 | 48 | 19200000 | 28 | 11200000 |
| `proc500k` | 500000 | 48 | 24000000 | 28 | 14000000 |

Candidate `GetDesc`/SRV probe strings (`count=1,3,7,129,50000,400000,500000`): `["count=1:stride=28:byteWidth=28:srvOk=1", "count=3:stride=28:byteWidth=84:srvOk=1", "count=7:stride=28:byteWidth=196:srvOk=1", "count=129:stride=28:byteWidth=3612:srvOk=1", "count=50000:stride=28:byteWidth=1400000:srvOk=1", "count=400000:stride=28:byteWidth=11200000:srvOk=1", "count=500000:stride=28:byteWidth=14000000:srvOk=1"]`

#### Explicit `SetCatalog` Upload Timing (Interleaved `S1, S3` Process Pairs, 4 Warmups + 20 `steady_clock` Samples/Process)

- Same temporary C++ upload harness source (`upload_s3_harness.cpp`, retained) linked against baseline (`a44a1ec`/`9a37e33` S1 48-byte `SetCatalog`) and candidate (28-byte `SetCatalog`) libs, statically linked exes run alternately `S1, S3` for 4 pairs = 4 S1 process runs + 4 S3 process runs = **80 samples/catalog per side**, `ResizeTarget(1920,1080)` hardware D3D11 device, isolated APPDATA/CWD (`0` files created). Raw `samplesMs` arrays for all 8 process JSONs preserved in `upload_measurements.json` under `interleavedRuns`.

| Catalog | Samples (S1/S3) | S1 mean / median / min–max ms | S3 mean / median / min–max ms | Mean reduction % | Median Δ ms (S3-S1) | Mean paired reduction ms | Paired t | S1 process run means ms | S3 process run means ms |
|---|---:|---|---|---:|---:|---:|---:|---|---|
| `proc50k` | 80/80 | 13.7242 / 13.6709 / 12.67–15.62 | 13.3413 / 13.2995 / 12.85–15.12 | 2.79% | -0.3715 | 0.3829 | 1.078 | [14.58, 12.913, 13.777, 13.627] | [13.322, 13.382, 13.301, 13.36] |
| `bundled400k` | 80/80 | 101.9561 / 98.4744 / 92.89–176.69 | 100.8135 / 97.2705 / 91.31–202.68 | 1.12% | -1.2039 | 1.1427 | 1.119 | [112.03, 100.728, 97.981, 97.084] | [112.667, 96.718, 96.865, 97.004] |
| `proc500k` | 80/80 | 273.9070 / 267.9631 / 258.88–426.19 | 270.1487 / 264.5189 / 253.22–424.77 | 1.37% | -3.4441 | 3.7583 | 1.197 | [280.745, 276.17, 268.796, 269.917] | [280.226, 263.505, 270.367, 266.497] |

- Interleaved upload run walls and stdout strings are in `upload_measurements.json` (`interleavedRuns`); all runs `rc=0` with `probesOk=true`. Process run means overlap on all three catalog sizes (50k S1 `[14.58, 12.913, 13.777, 13.627]` vs S3 `[13.322, 13.382, 13.301, 13.36]` ms), and paired `t` values (`1.078`, `1.119`, `1.197`) are below 2.

#### Benchmark Runs and Pixel Results (AMD 3 Repeats at 20/120; WARP 2/4)

| Run set | Run | rc | Wall (s) | Scenarios | `complete` / `referenceGrade` | Exact stdout |
|---|---|---:|---:|---:|---|---|
| Baseline | `hw_s3base_1` | 0 | 10.91 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\baseline\hardware\repeat_1` |
| Baseline | `hw_s3base_2` | 0 | 10.95 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\baseline\hardware\repeat_2` |
| Baseline | `hw_s3base_3` | 0 | 10.91 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\baseline\hardware\repeat_3` |
| Baseline | `warp_s3base` | 0 | 61.33 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\baseline\warp\timing` |
| Candidate | `hw_s3_1` | 0 | 10.76 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\variant\hardware\repeat_1` |
| Candidate | `hw_s3_2` | 0 | 10.49 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\variant\hardware\repeat_2` |
| Candidate | `hw_s3_3` | 0 | 10.75 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\variant\hardware\repeat_3` |
| Candidate | `warp_s3` | 0 | 60.31 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s3\variant\warp\timing` |

Baseline cross-repeat raw `.rgba` SHA: `36/36` and `36/36`. Candidate cross-repeat raw `.rgba` SHA: `36/36` and `36/36`. Fresh S1 baseline pixels vs retained S1 `variant` pixels cross-check: AMD `36/36`, WARP `36/36` bit-identical.

Pixel compare candidate vs fresh S1 baseline: AMD `bitIdenticalCount=36/36`, `allBitIdentical=True`, `worstMaxAbsDiffByte=0`, `worstMeanAbsDiffByte=0.0`, `worstRmsByte=0.0`; WARP `bitIdenticalCount=36/36`, `allBitIdentical=True`, `worstMaxAbsDiffByte=0`, `worstMeanAbsDiffByte=0.0`, `worstRmsByte=0.0`. Visual inspection (`ReadMediaFile`) of candidate 1440p `variant/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B, identical hash to baseline) and WARP `variant/warp/pixels/2560x1440_bundled400k_classic_angular.png` (`120,369` B): clean starfield/bloom, no artifacts.

#### Render Timing A/B Summary vs Fresh S1 Baseline (AMD, 3 Repeats Each, 20 Warmup / 120 Frames)

| Group | n | StarSplat gain % mean / med / min / max | StarSplat mean ms base -> var | StarSplat gain/SE min / med / max | Repeat relSD % med (base -> var) | Total GPU gain % mean / med / min / max | Total GPU mean ms base -> var | CPU submit gain % mean / med | Frame interval gain % mean / med |
|---|---:|---|---|---|---|---|---|---|---|
| All 36 | 36 | -2.9252 / -0.0787 / -30.5122 / +7.3156 | 0.223557 -> 0.222770 | -191.9762 / -3.6817 / 5.4632 | 0.0288 -> 0.0259 | +0.0352 / -0.3585 / -16.1605 / +7.0952 | 0.412127 -> 0.411025 | +3.7509 / +4.3348 | +0.6695 / +0.4367 |
| Classic 18 | 18 | -2.7657 / -0.1577 / -25.1753 / +7.3156 | 0.224605 -> 0.223222 | -163.5395 / -1.9187 / 5.4632 | 0.0671 -> 0.0260 | -0.0418 / -0.3222 / -16.1605 / +7.0952 | 0.377470 -> 0.375051 | +3.3419 / +2.0473 | +0.2044 / +0.4369 |
| SoftHdr 18 | 18 | -3.0846 / -0.0379 / -30.5122 / +6.9139 | 0.222509 -> 0.222318 | -191.9762 / -3.9926 / 2.2633 | 0.0220 -> 0.0259 | +0.1122 / -0.5891 / -1.9854 / +5.8585 | 0.446784 -> 0.446999 | +4.1598 / +5.2176 | +1.1346 / +0.2560 |
| proc500k 12 | 12 | +0.9910 / -0.0323 / -0.3129 / +7.3156 | 0.360554 -> 0.356753 | -68.5990 / -3.8818 / 0.9957 | 0.0137 -> 0.0092 | +0.5287 / -0.3807 / -1.5164 / +7.0952 | 0.549097 -> 0.546179 | +4.9383 / +5.0788 | +1.9987 / +0.5394 |
| bundled400k 12 | 12 | +0.3056 / -0.0460 / -1.1491 / +6.9139 | 0.284551 -> 0.283562 | -37.8397 / -1.8333 / 0.9144 | 0.0215 -> 0.0254 | -0.1533 / -0.6962 / -1.4284 / +5.8585 | 0.473393 -> 0.474085 | +0.3953 / -2.3578 | +0.0038 / -1.1544 |
| proc50k 12 | 12 | -10.0721 / -0.3201 / -30.5122 / +0.4185 | 0.025565 -> 0.027994 | -191.9762 / -6.3820 / 5.4632 | 0.1201 -> 0.1069 | -0.2697 / +0.8755 / -16.1605 / +3.6340 | 0.213891 -> 0.212812 | +5.9191 / +7.1813 | +0.0060 / +1.5407 |

All 36 per-scenario rows (`s1`/`s2` fields named `baseMean`/`varMean` from `s3_ab_analysis.json`):

| Scenario ID | StarSplat base ms | StarSplat var ms | StarSplat gain % | StarSplat gain/SE | Total GPU gain % |
|---|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_classic_legacy` | 0.032420 | 0.038247 | -17.9734 | -1.27 | -16.1605 |
| `1920x1080_proc50k_classic_angular` | 0.028263 | 0.028345 | -0.2893 | -8.97 | -0.0780 |
| `1920x1080_proc50k_softhdr_legacy` | 0.028294 | 0.028369 | -0.2663 | -9.84 | -1.7415 |
| `1920x1080_proc50k_softhdr_angular` | 0.028275 | 0.028374 | -0.3509 | -3.79 | -1.9854 |
| `1920x1080_proc500k_classic_legacy` | 0.358637 | 0.359277 | -0.1786 | -9.99 | -0.7396 |
| `1920x1080_proc500k_classic_angular` | 0.358594 | 0.359278 | -0.1909 | -10.05 | -0.3276 |
| `1920x1080_proc500k_softhdr_legacy` | 0.359149 | 0.359259 | -0.0306 | -3.57 | +0.1998 |
| `1920x1080_proc500k_softhdr_angular` | 0.359108 | 0.359229 | -0.0339 | -4.19 | +0.4287 |
| `1920x1080_bundled400k_classic_legacy` | 0.286485 | 0.286792 | -0.1072 | -0.81 | -0.9194 |
| `1920x1080_bundled400k_classic_angular` | 0.285169 | 0.285559 | -0.1367 | -2.57 | -0.6036 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.285349 | 0.285492 | -0.0501 | -6.71 | -0.3033 |
| `1920x1080_bundled400k_softhdr_angular` | 0.285393 | 0.285512 | -0.0420 | -5.64 | -0.3895 |
| `2560x1440_proc50k_classic_legacy` | 0.025941 | 0.030316 | -16.8664 | -25.92 | +3.4410 |
| `2560x1440_proc50k_classic_angular` | 0.022593 | 0.028281 | -25.1753 | -163.54 | +3.6340 |
| `2560x1440_proc50k_softhdr_legacy` | 0.021708 | 0.028331 | -30.5122 | -191.98 | +3.5310 |
| `2560x1440_proc50k_softhdr_angular` | 0.021731 | 0.028286 | -30.1632 | -107.39 | +2.2138 |
| `2560x1440_proc500k_classic_legacy` | 0.354915 | 0.356026 | -0.3129 | -68.60 | -0.3168 |
| `2560x1440_proc500k_classic_angular` | 0.383982 | 0.355891 | +7.3156 | 0.97 | +7.0952 |
| `2560x1440_proc500k_softhdr_legacy` | 0.354949 | 0.355826 | -0.2472 | -15.47 | -1.5164 |
| `2560x1440_proc500k_softhdr_angular` | 0.354851 | 0.355697 | -0.2384 | -16.57 | -1.1091 |
| `2560x1440_bundled400k_classic_legacy` | 0.281065 | 0.284005 | -1.0460 | -37.84 | -0.9185 |
| `2560x1440_bundled400k_classic_angular` | 0.280999 | 0.284228 | -1.1491 | -9.68 | -0.5392 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.280849 | 0.282802 | -0.6953 | -14.84 | -0.7888 |
| `2560x1440_bundled400k_softhdr_angular` | 0.303832 | 0.282826 | +6.9139 | 0.91 | +5.8585 |
| `3840x2160_proc50k_classic_legacy` | 0.024428 | 0.024326 | +0.4185 | 5.46 | +0.9390 |
| `3840x2160_proc50k_classic_angular` | 0.024382 | 0.024360 | +0.0907 | 1.36 | +0.8119 |
| `3840x2160_proc50k_softhdr_legacy` | 0.024358 | 0.024333 | +0.1008 | 0.63 | +1.5424 |
| `3840x2160_proc50k_softhdr_angular` | 0.024390 | 0.024360 | +0.1216 | 2.26 | +0.6154 |
| `3840x2160_proc500k_classic_legacy` | 0.377140 | 0.355162 | +5.8276 | 1.00 | +5.3200 |
| `3840x2160_proc500k_classic_angular` | 0.355135 | 0.355128 | +0.0018 | 0.24 | -0.4338 |
| `3840x2160_proc500k_softhdr_legacy` | 0.355056 | 0.355091 | -0.0098 | -1.00 | -1.2546 |
| `3840x2160_proc500k_softhdr_angular` | 0.355139 | 0.355176 | -0.0105 | -0.65 | -1.0012 |
| `3840x2160_bundled400k_classic_legacy` | 0.281357 | 0.281355 | +0.0010 | 0.08 | +0.1954 |
| `3840x2160_bundled400k_classic_angular` | 0.281379 | 0.281411 | -0.0115 | -1.09 | -1.1524 |
| `3840x2160_bundled400k_softhdr_legacy` | 0.281348 | 0.281345 | +0.0012 | 0.12 | -0.8509 |
| `3840x2160_bundled400k_softhdr_angular` | 0.281391 | 0.281421 | -0.0107 | -0.61 | -1.4284 |

#### Candidate Tests and Adjacent Verification (Before Revert — All Passed)

- Focused CTest 12 suites: Release `rc=0` wall `99.89s` (`100% tests passed, 0 tests failed out of 12`, CTest `99.63 sec`); Debug `rc=0` wall `195.15s` (`100% tests passed, 0 tests failed out of 12`, CTest `193.39 sec`).
- Full CTest on candidate: Debug `rc=0` wall `273.04s` (`100% tests passed, 0 tests failed out of 38`, CTest `272.00 sec`); Release `rc=0` wall `189.12s` (`100% tests passed, 0 tests failed out of 38`, CTest `189.09 sec`). Candidate `docAudit rc=0`.
- Candidate adjacent checks: install `rc=0`; external `find_package` consumer cfg/build/run `rc=[0, 0, 0]`, exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, CWD files `[]`; `--version` `[0, 'TheStars Generator 0.1.0\n']`; `--smoke` `rc=0` exact stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`, uses temp install `RealSky.bin` = `True`, isolated APPDATA entries `0`.
- Candidate unit tests added in `D3D11RendererTests.cpp` (all passed inside suites above): stride-28 `CreateStructuredBuffer` `GetDesc` checks for `n = 1,3,7,129`, unused-field invariance (`catB` differing in IDs/`DistancePc`/`SpectralType`/`TemperatureK`/`Hero` flag produced pixel-identical readback to `catA`), odd star counts `1,3,7,17,129` exact `CatalogStarCount`/`VisibleStarCount`, extreme magnitude render with `StateSnapshot` restoration. (Tests removed with revert; results recorded here and in `candidate_tests_and_adjacent.json`.)

#### Post-Revert Verification (Clean S1 `9a37e33` Tree)

- Builds: Release `rc=0` wall `21.15s` (`warning C` = `0`), Debug `rc=0` wall `10.45s` (`warning C` = `0`).
- Full CTest Debug: `rc=0` wall `201.89s` lines `['100% tests passed, 0 tests failed out of 38', 'Total Test time (real) = 201.86 sec']`. Full CTest Release: `rc=0` wall `90.32s` lines `['100% tests passed, 0 tests failed out of 38', 'Total Test time (real) =  90.29 sec']`. `docAudit rc=0`. (Adjacent install/consumer/smoke already passed on identical source at candidate; S1 baseline adjacent also previously passed on this exact code.)

#### Preservation, Cleanup, and Retained Paths

- Protected manifest `6288` files (all `build/` outside `work/` — including S1 and S2 `experiments/` evidence and prior `optimization-ab`/`windows-msvc` artifacts — plus frozen `GATES.md`) verified `0` sha256/size/`mtime_ns` mismatches after C28 restore and cleanup (`protectedMismatchesAfterCleanup` = `0`).
- `HEAD` = `9a37e3324098a05e33b138b9ac5f3d2f63fa0925`, `git diff --name-only` before log update = `''` (empty — S3 code/test/docs fully reverted). `GATES.md` sha256 `a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456` unchanged. Real APPDATA exact (`appDataMismatches` = `0`, listing exact `True`); `Documents/TheStars` absent; `_deps` clean/pinned `{'imgui-src': {'headMatchesPin': True, 'gitStatusClean': True}, 'nlohmann_json-src': {'headMatchesPin': True, 'gitStatusClean': True}}`.
- Cleanup: `build/star-splat-ab/work/` children = `['build']` (isolated build tree kept at clean reverted S1 baseline `9a37e33` for S4); removed `7` temporary entries (upload harness source/target/exes, interleaved upload temp JSONs in scratch — consolidated raw into retained `upload_measurements.json`, raw captures, install/consumer/smoke dirs, scratch scripts/logs/manifests/backups). `__pycache__` = `0` repo-wide; top-level temp scripts deleted.

Retained S3 evidence under `build/star-splat-ab/experiments/s3/` (`343` files, `69,171,649` bytes = `69.172` MB):
- `experiments/s3/candidate_builds_slots_layout.json` — `2,356` bytes
- `experiments/s3/candidate_tests_and_adjacent.json` — `14,907` bytes
- `experiments/s3/cleanup_and_preservation.json` — `1,207` bytes
- `experiments/s3/layout_and_asm_info.json` — `1,130` bytes
- `experiments/s3/post_revert_verification.json` — `8,921` bytes
- `experiments/s3/s3_ab_analysis.json` — `89,814` bytes
- `experiments/s3/s3_candidate_files.json` — `907` bytes
- `experiments/s3/s3_candidate_runs_and_tools.json` — `9,083` bytes
- `experiments/s3/StarSplat.vert.baseline_48B.asm` — `8,189` bytes
- `experiments/s3/StarSplat.vert.candidate_s3_28B.asm` — `7,903` bytes
- `experiments/s3/upload_measurements.json` — `29,459` bytes
- `experiments/s3/upload_s3_harness.cpp` — `5,804` bytes
- `baseline/` — fresh S1 AMD `hardware/repeat_{1,2,3}/` reports, `hardware/pixels/`, `hardware/noise_summary.json`, WARP `warp/timing/` and `warp/pixels/`, fresh-vs-retained-S1 pixel compare JSONs, `baseline_meta.json`.
- `variant/` — S3 candidate AMD `hardware/repeat_{1,2,3}/`, `hardware/pixels/`, `hardware/noise_summary.json`, WARP `warp/timing/` and `warp/pixels/`, pixel compare JSONs vs S1 baseline.

### S4 Experiment — GPU Visibility Compaction Evaluation — Raw Evidence and REVERT Verdict (2026-12-26)

- S4 baseline: `HEAD` = `40b056b124f95d9ddb822e0ade1e0afdece038c4` (S1 accepted `a44a1ec`; S2/S3 reverted). No commits, no pushes, no final audit begun. Frozen `GATES.md` SHA-256 unchanged (`a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456`). Final post-revert `HEAD` = `40b056b124f95d9ddb822e0ade1e0afdece038c4` == `origin/main`.
- Environment: isolated offline build tree `build/star-splat-ab/work/build` (`FETCHCONTENT_FULLY_DISCONNECTED=ON`, `_deps` pins clean: `imgui-src` `True`, `nlohmann_json-src` `True`), `fxc` `10.0.26100.0`, GPU AMD Radeon RX 6750 XT driver `32.0.21045.29003`, CPU Ryzen 5 3600. All benchmark/upload/moving/CTest/consumer/smoke runs used isolated `APPDATA` and clean CWD with `THESTARS_*` cleared (and isolated smoke env vars for `--smoke`).

**Verdict: REVERT** — candidate implemented and given full A/B verification, then reverted via `git restore --source=HEAD --` of all 12 modified tracked candidate files to `40b056b124f95d9ddb822e0ade1e0afdece038c4` and deletion of new untracked `shaders/StarSplatCompact.compute.hlsl` plus cleanup of generated candidate shader artifacts.

Grounds for REVERT (prompt rules applied: "Measure any additive-order numerical differences from atomic compaction; explain them and revert if they are meaningful", "Ensure ... export, and device/state tests work", "Revert if the gain does not exceed noise or complexity/correctness cost is unjustified"):
1. **GPU timing gain is real and far beyond noise**: 5-pair interleaved AMD StarSplat pass gain mean `+82.87%` / median `+81.90%` (`gain/SE` median `478.50`), total GPU gain mean `+38.53%` / median `+47.72%` (compute and indirect draw are inside the `StarSplat` timer bracket). Non-interleaved 3-repeat A/B and moving-camera GPU pass timings agree (`+80%` to `+90%` StarSplat gain).
2. **Atomic compaction is non-deterministic frame-to-frame and breaks documented/tested deterministic output contracts**: `AppendStructuredBuffer<uint>` hardware append order varies with thread scheduling, so overlapping Gaussian splats are blended additively (`ONE, ONE`) into the `R11G11B10_FLOAT` HDR target in different order every render. Float addition is non-associative, producing tiny additive-order LSB differences that change caller output across repeated renders of the same catalog:
   - Candidate RGBA8 cross-repeat bit-identity on AMD: only `1/36` scenarios for repeat 1 vs repeat 2 and `0/36` for repeat 1 vs repeat 3 (raw `.rgba` SHA equal counts `r1EqR2=1`, `r1EqR3=0`, `r2EqR3=2`). Candidate vs S1 baseline bit-identical: `2/36` AMD, `23/36` WARP. Magnitudes are tiny at RGBA8 (max `2`/`255` byte on AMD, `1`/`255` on WARP; mean abs diff `~2.0e-5` byte, RMS `~0.0046` byte) but non-zero and non-deterministic.
   - At the renderer's `R32G32B32A32_FLOAT` test target level, differences are larger and widespread: `D3D11GpuTimerTests` reported up to `diffFloats=246574` (of `3,686,400` floats) with `maxAbsDiff=0.013738` in Release (and `diffFloats=318427`, `maxAbsDiff=0.0126009` in Debug) between renders with different timing-bracket arrangements or GPU timing on vs off, and `diffFloats=8858` between two renderer instances on identical input.
   - Consequently **6 of 38 CTest suites fail on candidate in BOTH Release and Debug** (full CTest `32/38` pass on both; focused 12 suites `6/12` pass on both): `Generator.ShellSmoke` (generator `--smoke` `reviewSelfChecks` deterministic self-check fails with rc `1`), `D3D11CubemapTests` (RealSky and expanded cubemap deterministic repeat), `D3D11GpuTimerTests` (bit-identical output with timing enabled/disabled and fake timer brackets), `D3D11NativeSafetyTests` (12 matrix rows whose pass criteria include `refPixels` exact-equality across separate renders: `B02`, `B03`, `S01` WARP/HW, `S02` WARP/HW, `S03` WARP/HW, `S04` WARP/HW, `S05` WARP/HW), `D3D11RendererTests` (3 real-catalog repeated-render bit-identity checks), and `Application.ExportTests` (repeated export byte-identical PNGs and no-overwrite byte-identity fail: `deterministicRepeat=0 noOverwritePreserved=0`). Note: within these same tests, state restoration, rollback error/status checks, ref counts, and zero-allocation checks PASSED (`S01 badCases=0` across all 20 factory-fault cases, `S04 factory badCases=0`, `escapes=0 nonFailure=0 refLeaks=0`, `allocationsOver200=0`, `deviceRefDelta=0`, and `D3D11StateTests` and `D3D11ResourceTests` pass cleanly).
   - All newly added S4 unit tests themselves passed (`0` `FAIL: S4` lines in final candidate runs): empty, 9-star all-visible grid vs `ProjectStar` centroids/count, behind-camera zero RGB, far-offscreen zero RGB, rotated `RealSky` 4000-star subset visible count matching CPU + positive flux + cubemap export, overlap repeat flux conservation within 1%, and caller CS shader/CB0/SRV0/UAV0 restoration plus caller `Append` UAV counter (`13`) preservation across success Render, simulated failure Render, and `RenderCubemapFace`.
   - Explanation / why not a small fix: deterministic order-preserving compaction would require replacing hardware append with a multi-dispatch GPU prefix-sum + scatter (and re-verifying all bit-identity gates), materially increasing complexity and dispatches beyond the single-evaluation atomic compaction requested. The tested atomic candidate's additive-order non-determinism is meaningful because it violates existing renderer/export/smoke contracts, so the candidate was reverted rather than weakening those tests.

#### Candidate Design and Resources (Implemented Then Reverted)

- New `shaders/StarSplatCompact.compute.hlsl` (`cs_5_0`, `[numthreads(64,1,1)]`): one thread per catalog entry; early-out bounds `index >= CatalogCount`; duplicates the exact S1 VS culling expressions (CB finite block, `StarCatalog[index]` load, star finite block, `RotateCatalogDirection` + finite check, `viewX/Y/Z` finite and `viewZ > kBehindCameraLimitZ`, `tanHalfFovY` check, `ComputeSigmaPixels` + `halfExtentPx`, `ndc`/`centerPx` bounds check, `flux`/`colorFlux` finite check) and calls `VisibleIndices.Append(index)` on `AppendStructuredBuffer<uint> VisibleIndices : register(u0)`. Reads existing `StarSplatConstants` CB at CS `b0` (`StarSplatCB`, no extra CB Map) and `StarCatalog` SRV at CS `t0`.
- `SetCatalog` preallocated all compaction resources via `D3D11ResourceFactory` (local `ComPtr` staging committed only after all succeed -> strong rollback; device-removal HRESULTs tracked via `trackResult`):
  - `catalog.visibleIndices`: structured buffer stride `4` bytes (`sizeof(uint)`), `elementCount = max(1, count)`, `SRV | UAV` bind flags; `catalog.visibleIndicesUav` created with explicit `D3D11_UNORDERED_ACCESS_VIEW_DESC` (`Format = DXGI_FORMAT_UNKNOWN`, `BUFFER`, `NumElements = allocVisibleCount`, `Flags = D3D11_BUFFER_UAV_FLAG_APPEND` — required by D3D11 for both `Append()` and `CopyStructureCount` source); `catalog.visibleIndicesSrv` default structured SRV; `catalog.indirectArgs` 16-byte `D3D11_USAGE_DEFAULT` buffer with `MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS` and initial args `{4, 0, 0, 0}` (`VertexCountPerInstance=4`, `InstanceCount=0`, `StartVertexLocation=0`, `StartInstanceLocation=0`). Note: default `BindFlags=0` with `USAGE_DEFAULT` was accepted by D3D11 when `DRAWINDIRECT_ARGS` misc flag is set (verified by `factory_probe` and debug layer).
  - Factory call counts: `D3D11Renderer::Create` `18 -> 19` (added `renderer.starSplatCompactCS` via new internal factory `D3D11ResourceFactory::CreateComputeShader`); `SetCatalog` non-empty `2 -> 6` and empty `0 -> 4` factory calls. Updated `D3D11NativeSafetyTests` `C01–C03` factory count check to `19U` (loops dynamically cover all 19 ordinals for before/after-create E_FAIL and all 3 removal HRESULTs, and debug `D03` partial-create rollback) and `S01` to measure/verify `6` non-empty and `4` empty factory calls (`cases=20 badCases=0`).
  - Per-catalog extra GPU buffer bytes (`4 * max(1, count)` visible indices + `16` indirect args bytes):
    - `proc50k` (50,000): index buffer `200,000` B + indirect `16` B (`200,016` B + UAV/SRV objects)
    - `bundled400k` (400,000): index buffer `1,600,000` B + indirect `16` B (`1,600,016` B + objects)
    - `proc500k` (500,000): index buffer `2,000,000` B + indirect `16` B (`2,000,016` B + objects)
- `StarSplat.vert.hlsl` (`shaders/`): added `StructuredBuffer<uint> StarIndices : register(t1);`, changed `StarCatalog[instanceID]` to `uint catalogIndex = StarIndices[instanceID]; const StarData star = StarCatalog[catalogIndex];`. All other VS math/guards unchanged; `GpuStarData` stays `48` bytes (`sizeof`/`offsetof` unchanged), `ShaderLayout.hlsli` unchanged, public API and `RenderPass` enum values unchanged (`StarSplat=0..Composite=5, Count=6`), `RenderPass::StarSplat` GPU timer brackets wrap compute + `CopyStructureCount` + draw.
- Star pass draw block in `D3D11Renderer::Render` inside `BeginPass(StarSplat)`/`EndPass(StarSplat)`: clears internal HDR target; for `CatalogCount > 0` (and preallocated resources non-null) unbinds VS SRV slots 0..1, binds `VisibleIndicesUav` at CS UAV slot 0 with `initialCounts` pointer to `0` (resets append counter on bind), binds CS shader, `StarSplatCB` at CS `b0`, `CatalogSrv` at CS `t0`, `Dispatch(ceil(CatalogCount/64), 1, 1)`, unbinds CS UAV0 with `nullptr` initial counts (preserves counter), `CopyStructureCount(IndirectArgsBuffer, 4, VisibleIndicesUav)` (GPU counter -> `InstanceCount` at byte 4; no CPU readback, no `Map`, no heap allocation), then normal OM/IA/VS/PS setup with `VSSetShaderResources(0, 2, {CatalogSrv, VisibleIndicesSrv})` and `DrawInstancedIndirect(IndirectArgsBuffer, 0)`. For `CatalogCount == 0` (including before first `SetCatalog` or after empty `SetCatalog`) skips dispatch/draw after HDR clear (draws zero instances identically to S1).
- `D3D11RenderStateScope` extended to capture/restore `CSGetShader`/`CSSetShader`, CS CB0, CS SRV0, and CS UAV0 (`CSSetUnorderedAccessViews` with `nullptr` initial counts on restore so caller append counters are never modified; unbinds CS UAV0 before restoring CS slots; `.Reset()` all new `ComPtr` members for symmetric COM ref release).
- Candidate docs/tests touched: `CHANGELOG.md` (`Unreleased` bullet), `docs/INTEGRATION.md` (`SetCatalog` compaction preallocation sentence), `D3D11ResourceTests.cpp` (3 `CreateComputeShader` invalid-input checks), `D3D11RendererTests.cpp` (S4 block above), `D3D11NativeSafetyTests.cpp` (factory ordinal updates). All reverted to `HEAD`.

#### Instruction Slots and Assembly Listings

- Baseline asm: `StarSplat.vert.baseline_s1.asm`; candidate asm: `StarSplat.vert.candidate_s4.asm` and `StarSplatCompact.compute.candidate_s4.asm`; post-revert asm: `StarSplat.vert.post_revert.asm` (byte-identical to baseline asm).

| Metric | Baseline S1 | Candidate S4 | Post-revert |
|---|---:|---:|---:|
| VS fxc approx instruction slots | 172 | 173 | 172 |
| VS non-comment lines after `vs_5_0` | 182 | 184 | 182 |
| VS non-comment excl `dcl_*`/`else`/`endif` | 164 | 165 | 164 |
| PS fxc approx instruction slots | 20 | 20 | 20 |
| Compact CS fxc approx instruction slots | n/a | 139 (non-comment 146, excl dcl/else/endif 131) | removed |

#### Benchmark Runs and Pixel Comparisons (AMD 3 Repeats at 20 Warmup / 120 Frames; WARP 2/4)

- Candidate builds: Release `rc=0` wall `10.83s` `warningC=0`, Debug `rc=0` wall `7.19s` `warningC=0`. Baseline clean builds: Release wall `191.23s` `rc=0` `warningC=0`, Debug wall `140.73s` `rc=0` `warningC=0`.

| Run set | Run | rc | Wall (s) | Scenarios | `complete` / `referenceGrade` | Exact stdout |
|---|---|---:|---:|---:|---|---|
| Baseline | `hw_s4base_1` | 0 | 10.57 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\baseline\hardware\repeat_1` |
| Baseline | `hw_s4base_2` | 0 | 10.34 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\baseline\hardware\repeat_2` |
| Baseline | `hw_s4base_3` | 0 | 10.44 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\baseline\hardware\repeat_3` |
| Baseline | `warp_s4base` | 0 | 62.06 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\baseline\warp\timing` |
| Candidate | `hw_s4_1` | 0 | 9.70 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\variant\hardware\repeat_1` |
| Candidate | `hw_s4_2` | 0 | 9.29 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\variant\hardware\repeat_2` |
| Candidate | `hw_s4_3` | 0 | 10.15 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\variant\hardware\repeat_3` |
| Candidate | `warp_s4` | 0 | 70.29 | 36 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\star-splat-ab\experiments\s4\variant\warp\timing` |

- All runs had `appDataFilesCreated=0` and `cwdFilesCreated=0` in isolated APPDATA/CWD. Baseline cross-repeat raw `.rgba` SHA equality: `r1EqR2=36`, `r1EqR3=36`, `m2=36` (`36/36` all). Fresh baseline pixels vs retained S1 `experiments/s1/variant` pixels: AMD `36/36` bit-identical (`allBitIdentical=True`), WARP `36/36` (`allBitIdentical=True`).
- Candidate cross-repeat raw `.rgba` SHA equality (computed before `pack` deletes raw `.rgba`): `r1EqR2=1`, `r1EqR3=0`, `r2EqR3=2` out of `36` (SHA maps for r1/r2/r3 retained in `s4_ab_analysis.json` `crossRepeatRawShaMaps`).

| Pixel comparison (`benchmark_pixels.py compare` on packed `.rgba.zlib`) | Bit-identical scenarios | allBitIdentical | worstMaxAbsDiffByte | worstMeanAbsDiffByte | worstRmsByte |
|---|---:|---|---:|---:|---:|
| Candidate AMD r1 vs fresh S1 AMD baseline | 2/36 | False | 2 | 2.009387860e-05 | 0.004624 |
| Candidate WARP vs fresh S1 WARP baseline | 23/36 | False | 1 | 3.215020576e-07 | 0.000567 |
| Candidate AMD repeat 1 vs repeat 2 (run-to-run determinism) | 1/36 | False | 2 | 2.764917695e-05 | 0.005584 |
| Candidate AMD repeat 1 vs repeat 3 (run-to-run determinism) | 0/36 | False | 2 | 2.555941358e-05 | 0.005150 |

- Visual inspection (`ReadMediaFile`) of 1440p images: candidate AMD `variant/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,832` B) vs baseline `baseline/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B) and candidate WARP `variant/warp/pixels/2560x1440_bundled400k_classic_angular.png` (`120,368` B) vs baseline WARP (`120,369` B). Starfield positions, PSF shapes, bloom, and black background look visually clean and indistinguishable to the eye (no missing stars, tiling, or block artifacts), consistent with tiny max `1–2/255` byte additive-order diffs; visual cleanliness does not satisfy bit-exact repeat determinism contracts.

#### Static Render Timing A/B vs Fresh S1 Baseline (AMD, 3 Repeats Each, 20 Warmup / 120 Frames)

| Group | n | StarSplat gain % mean / med / min / max | StarSplat mean ms base -> var | StarSplat gain/SE min / med / max | Repeat relSD % med (base -> var) | Total GPU gain % mean / med / min / max | Total GPU mean ms base -> var | CPU submit gain % mean / med | Frame interval gain % mean / med |
|---|---:|---|---|---|---|---|---|---|---|
| All 36 | 36 | +81.6898 / +81.5136 / +71.3202 / +93.8575 | 0.223614 -> 0.045413 | 5.5481 / 226.5038 / 1264.6676 | 0.0251 -> 3.2456 | +36.5928 / +46.9954 / -4.0737 / +60.6625 | 0.411791 -> 0.238963 | -18.1605 / -19.5280 | +30.4072 / +38.0522 |
| Classic 18 | 18 | +81.4470 / +81.5136 / +71.3202 / +93.8575 | 0.224824 -> 0.046750 | 5.5481 / 153.7282 / 1264.6676 | 0.0321 -> 4.8390 | +37.8584 / +47.4850 / -4.0737 / +60.6625 | 0.376933 -> 0.208760 | -19.4899 / -19.9078 | +30.7780 / +38.2915 |
| SoftHdr 18 | 18 | +81.9327 / +81.3277 / +73.7490 / +92.5102 | 0.222405 -> 0.044077 | 55.1333 / 254.9453 / 875.6259 | 0.0195 -> 2.7968 | +35.3273 / +40.8448 / +5.1127 / +52.6055 | 0.446649 -> 0.269165 | -16.8312 / -18.4558 | +30.0365 / +35.7831 |
| proc500k 12 | 12 | +77.2784 / +78.1485 / +71.3202 / +81.5759 | 0.359295 -> 0.081746 | 9.5278 / 218.0322 / 640.2568 | 0.0146 -> 2.9469 | +50.7470 / +51.8197 / +40.8421 / +60.6625 | 0.549133 -> 0.275169 | -17.4717 / -19.0968 | +42.7955 / +42.9097 |
| bundled400k 12 | 12 | +82.3108 / +83.3483 / +74.4331 / +87.6390 | 0.283419 -> 0.050213 | 141.6703 / 237.5217 / 597.9837 | 0.0195 -> 3.5255 | +48.3119 / +49.1911 / +39.8339 / +54.3120 | 0.473161 -> 0.248419 | -13.0481 / -12.7597 | +39.6262 / +39.4390 |
| proc50k 12 | 12 | +85.4803 / +83.6659 / +74.2463 / +93.8575 | 0.028130 -> 0.004281 | 5.5481 / 281.9474 / 1264.6676 | 0.3339 -> 3.2003 | +10.7196 / +9.4345 / -4.0737 / +24.5217 | 0.213078 -> 0.193300 | -23.9618 / -23.9483 | +8.8000 / +4.7330 |

All 36 per-scenario rows from `s4_ab_analysis.json`:

| Scenario ID | StarSplat base ms | StarSplat var ms | StarSplat gain % | StarSplat gain/SE | Total GPU gain % |
|---|---:|---:|---:|---:|---:|
| `1920x1080_bundled400k_classic_angular` | 0.285792 | 0.067477 | +76.3896 | 141.67 | +53.0071 |
| `1920x1080_bundled400k_classic_legacy` | 0.287309 | 0.073456 | +74.4331 | 165.79 | +47.2774 |
| `1920x1080_bundled400k_softhdr_angular` | 0.285636 | 0.059842 | +79.0495 | 225.99 | +51.1249 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.285592 | 0.059207 | +79.2686 | 150.16 | +52.6055 |
| `1920x1080_proc500k_classic_angular` | 0.359408 | 0.103077 | +71.3202 | 105.53 | +54.5814 |
| `1920x1080_proc500k_classic_legacy` | 0.388570 | 0.097647 | +74.8702 | 9.53 | +60.6625 |
| `1920x1080_proc500k_softhdr_angular` | 0.359408 | 0.092716 | +74.2031 | 317.99 | +51.3443 |
| `1920x1080_proc500k_softhdr_legacy` | 0.359419 | 0.094351 | +73.7490 | 244.54 | +52.0174 |
| `1920x1080_proc50k_classic_angular` | 0.028362 | 0.005186 | +81.7148 | 1264.67 | +24.5217 |
| `1920x1080_proc50k_classic_legacy` | 0.038784 | 0.009988 | +74.2463 | 5.55 | -4.0737 |
| `1920x1080_proc50k_softhdr_angular` | 0.028468 | 0.005209 | +81.7008 | 266.31 | +17.3478 |
| `1920x1080_proc50k_softhdr_legacy` | 0.028539 | 0.005409 | +81.0481 | 86.57 | +17.0892 |
| `2560x1440_bundled400k_classic_angular` | 0.282586 | 0.048311 | +82.9041 | 388.36 | +54.3120 |
| `2560x1440_bundled400k_classic_legacy` | 0.282774 | 0.055035 | +80.5376 | 313.53 | +49.0627 |
| `2560x1440_bundled400k_softhdr_angular` | 0.282513 | 0.045788 | +83.7926 | 249.05 | +49.3194 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.282479 | 0.045461 | +83.9065 | 260.84 | +50.0836 |
| `2560x1440_proc500k_classic_angular` | 0.355863 | 0.079496 | +77.6610 | 210.24 | +56.2054 |
| `2560x1440_proc500k_classic_legacy` | 0.355886 | 0.087657 | +75.3692 | 94.69 | +52.9773 |
| `2560x1440_proc500k_softhdr_angular` | 0.355730 | 0.075998 | +78.6360 | 235.74 | +51.6614 |
| `2560x1440_proc500k_softhdr_legacy` | 0.355735 | 0.074307 | +79.1118 | 225.83 | +51.9781 |
| `2560x1440_proc50k_classic_angular` | 0.028126 | 0.003711 | +86.8044 | 16.34 | +16.9792 |
| `2560x1440_proc50k_classic_legacy` | 0.030762 | 0.004425 | +85.6170 | 23.40 | +9.8735 |
| `2560x1440_proc50k_softhdr_angular` | 0.028460 | 0.005235 | +81.6073 | 297.59 | +9.9253 |
| `2560x1440_proc50k_softhdr_legacy` | 0.028462 | 0.005209 | +81.6996 | 512.41 | +8.9955 |
| `3840x2160_bundled400k_classic_angular` | 0.281629 | 0.036562 | +87.0178 | 197.50 | +46.7134 |
| `3840x2160_bundled400k_classic_legacy` | 0.281516 | 0.034798 | +87.6390 | 178.23 | +46.4632 |
| `3840x2160_bundled400k_softhdr_angular` | 0.281624 | 0.039421 | +86.0023 | 296.11 | +39.8339 |
| `3840x2160_bundled400k_softhdr_legacy` | 0.281572 | 0.037200 | +86.7885 | 597.98 | +39.9392 |
| `3840x2160_proc500k_classic_angular` | 0.355383 | 0.065919 | +81.4514 | 100.47 | +47.6926 |
| `3840x2160_proc500k_classic_legacy` | 0.355289 | 0.065459 | +81.5759 | 64.97 | +48.1535 |
| `3840x2160_proc500k_softhdr_angular` | 0.355460 | 0.072122 | +79.7103 | 640.26 | +40.8476 |
| `3840x2160_proc500k_softhdr_legacy` | 0.355389 | 0.072203 | +79.6835 | 227.02 | +40.8421 |
| `3840x2160_proc50k_classic_angular` | 0.024384 | 0.001796 | +92.6363 | 475.31 | +8.6199 |
| `3840x2160_proc50k_classic_legacy` | 0.024413 | 0.001500 | +93.8575 | 578.04 | +8.4219 |
| `3840x2160_proc50k_softhdr_angular` | 0.024410 | 0.001828 | +92.5102 | 875.63 | +5.8226 |
| `3840x2160_proc50k_softhdr_legacy` | 0.024387 | 0.001873 | +92.3207 | 55.13 | +5.1127 |

#### Interleaved Benchmark Timing (5 Process Pairs `S1, S4` Alternating, 20 Warmup / 120 Frames, No Capture-Dir)

All pairs ran on idle GPU without capture overhead; all 10 runs `rc=0`, `complete=True`, `36/36` scenarios (`interleaved_ab_analysis.json`, `interleaved_runs_manifest.json`). Final cumulative 5-pair results:

| Group | n | StarSplat gain % mean / med / min / max | StarSplat mean ms base -> var | StarSplat gain/SE min / med / max | Repeat relSD % med (base -> var) | Total GPU gain % mean / med / min / max | Total GPU mean ms base -> var | CPU submit gain % mean / med | Frame interval gain % mean / med |
|---|---:|---|---|---|---|---|---|---|---|
| All 36 | 36 | +82.8653 / +81.9017 / +74.6255 / +96.7312 | 0.221638 -> 0.042214 | 46.6229 / 478.5032 / 5045.2029 | 0.0298 -> 2.0595 | +38.5331 / +47.7239 / +2.5005 / +57.8914 | 0.408324 -> 0.231694 | -8.9020 / -8.8343 | +32.9598 / +39.5571 |
| Classic 18 | 18 | +83.6602 / +82.2864 / +74.6255 / +96.7312 | 0.221920 -> 0.042564 | 46.6229 / 496.0340 / 2285.5601 | 0.0454 -> 2.0595 | +39.8966 / +48.4708 / +2.5005 / +57.8914 | 0.373182 -> 0.201619 | -10.0312 / -10.7589 | +32.9243 / +39.7600 |
| SoftHdr 18 | 18 | +82.0704 / +80.9619 / +75.9157 / +94.2386 | 0.221355 -> 0.041865 | 81.7060 / 444.5152 / 5045.2029 | 0.0202 -> 1.8654 | +37.1695 / +40.7841 / +6.9647 / +56.5269 | 0.443467 -> 0.261770 | -7.7728 / -7.6683 | +32.9953 / +34.2287 |
| proc500k 12 | 12 | +78.5926 / +78.7213 / +74.6255 / +82.6624 | 0.356481 -> 0.076350 | 53.4180 / 389.0219 / 1344.4203 | 0.0214 -> 2.0833 | +51.8090 / +53.9148 / +40.5286 / +57.8914 | 0.541499 -> 0.266411 | -9.9082 / -12.6361 | +43.9524 / +46.2820 |
| bundled400k 12 | 12 | +83.4821 / +83.9905 / +77.3008 / +88.2035 | 0.282718 -> 0.046751 | 271.0687 / 497.1147 / 2285.5601 | 0.0234 -> 2.0079 | +49.7568 / +50.6988 / +39.1762 / +56.0573 | 0.469299 -> 0.240771 | -7.3078 / -7.2338 | +41.4817 / +42.2295 |
| proc50k 12 | 12 | +86.5211 / +86.8448 / +75.9157 / +96.7312 | 0.025714 -> 0.003543 | 46.6229 / 549.4951 / 5045.2029 | 0.1790 -> 1.5937 | +14.0333 / +14.6516 / +2.5005 / +27.7133 | 0.214174 -> 0.187901 | -9.4900 / -8.8343 | +13.4453 / +9.3995 |

#### Moving-Camera Rendering Timing (Interleaved 4 Process Pairs `S1, S4`, `2560x1440`, 30 Warmup + 180 Unique GPU Samples/Config)

- Harness (`moving_s4_harness.cpp` retained): continuous yaw `0.0038 rad/frame` + pitch oscillation (`SetMinimumVisibleCountRefreshInterval(250.0)`), offscreen `R8G8B8A8_UNORM` RTV, hardware AMD device, same camera sequence in S1 and S4 processes, StarSplat and total GPU times read from `GetStatistics()` deduplicated by `GpuTimingsFrameSequence`. All 8 process runs `rc=0`, `180` samples per config (`moving_measurements.json`).

| Catalog | Bloom | Moving StarSplat S1 -> S4 mean ms (gain %) | Moving Total GPU S1 -> S4 mean ms (gain %) | S1 StarSplat process means ms | S4 StarSplat process means ms |
|---|---|---|---|---|---|
| `proc50k` | classic | 0.03811 -> 0.00674 (+82.3217%) | 0.20796 -> 0.20304 (+2.3692%) | [0.0369, 0.0397, 0.0356, 0.0402] | [0.009, 0.0063, 0.0047, 0.007] |
| `proc50k` | softhdr | 0.02930 -> 0.00583 (+80.1169%) | 0.23469 -> 0.22326 (+4.8707%) | [0.0282, 0.0302, 0.0292, 0.0297] | [0.0057, 0.0061, 0.0059, 0.0057] |
| `bundled400k` | classic | 0.34152 -> 0.05626 (+83.5255%) | 0.49534 -> 0.21213 (+57.1749%) | [0.3403, 0.3414, 0.3415, 0.3429] | [0.0611, 0.0537, 0.055, 0.0552] |
| `bundled400k` | softhdr | 0.33851 -> 0.03246 (+90.4118%) | 0.55939 -> 0.23158 (+58.6010%) | [0.3388, 0.3386, 0.3378, 0.3388] | [0.0306, 0.0334, 0.0327, 0.0331] |
| `proc500k` | classic | 0.44668 -> 0.08038 (+82.0057%) | 0.60251 -> 0.21550 (+64.2336%) | [0.4673, 0.4282, 0.4252, 0.466] | [0.0808, 0.0799, 0.0801, 0.0807] |
| `proc500k` | softhdr | 0.43774 -> 0.08238 (+81.1809%) | 0.66391 -> 0.27944 (+57.9104%) | [0.4228, 0.4528, 0.4526, 0.4227] | [0.0833, 0.0818, 0.0836, 0.0809] |

#### `SetCatalog` Upload/Setup Cost (Interleaved 4 Process Pairs `S1, S4`, 4 Warmups + 20 `steady_clock` Samples/Process)

- Same harness source (`upload_s4_harness.cpp`, retained) linked against S1 baseline libs (`Upload_S1.exe`) and candidate libs (`Upload_S4.exe`), hardware D3D11 device `ResizeTarget(1920,1080)`, isolated APPDATA/CWD (`0` files created). Times include S4's extra 4 compaction factory allocations in `SetCatalog` (80 pooled samples/side).

| Catalog | Samples (S1/S4) | S1 mean / median / min–max ms | S4 mean / median / min–max ms | Mean reduction % | Median Δ ms (S4-S1) | Mean paired reduction ms | Paired t (n=80) | Run-mean paired t (n=4) | S1 process run means ms | S4 process run means ms |
|---|---:|---|---|---:|---:|---:|---:|---:|---|---|
| `proc50k` | 80/80 | 14.6674 / 14.6031 / 13.62–17.42 | 14.4469 / 14.2593 / 13.69–16.34 | 1.50% | -0.3438 | 0.2205 | 2.566 | 1.159 | [14.862, 15.191, 14.019, 14.598] | [14.174, 14.968, 14.262, 14.384] |
| `bundled400k` | 80/80 | 102.0961 / 100.1172 / 94.63–114.54 | 100.6666 / 100.3072 / 94.73–111.94 | 1.40% | 0.1900 | 1.4294 | 2.402 | 1.137 | [102.553, 104.537, 100.058, 101.236] | [100.098, 100.463, 101.91, 100.196] |
| `proc500k` | 80/80 | 303.0135 / 293.4543 / 278.94–397.52 | 299.8383 / 292.2252 / 279.64–407.31 | 1.05% | -1.2291 | 3.1752 | 1.001 | 0.737 | [310.084, 292.518, 319.424, 290.028] | [301.594, 296.945, 306.919, 293.896] |

- Upload/setup differences are small (`~1.05%–1.50%` mean reductions, `proc50k`/`bundled400k` pooled paired `t` ~`2.4–2.6` but `proc500k` `t=1.00`, run-mean paired `t` computed in `upload_measurements.json` and process run means overlapping heavily on `bundled400k`/`proc500k`) — i.e., S4 preallocation adds fixed per-`SetCatalog` GPU object creation cost without a meaningful steady upload improvement.

#### Candidate Tests and Adjacent Verification (Before Revert; No Auto-Retry Loops)

- Focused CTest 12 suites (renderer/timer/state/native/resource/cubemap/benchmark/ExportTests/CLI.Generate/CLI.Benchmark/ShellSmoke/Version): Release `rc=8` wall `57.15s` (`50% tests passed, 6 tests failed out of 12`); Debug `rc=8` wall `136.95s` (`50% tests passed, 6 tests failed out of 12`).
- True full CTest (`ALL` 38 tests): Release `rc=8` wall `93.21s` lines `['84% tests passed, 6 tests failed out of 38', 'Total Test time (real) =  93.18 sec']`; Debug `rc=8` wall `185.45s` lines `['84% tests passed, 6 tests failed out of 38', 'Total Test time (real) = 185.42 sec']`. (An earlier `run_candidate_tests.py` label-only pass re-ran the 12-suite regex into temporary `cand_full_*` files; those were overwritten by the true full `ALL` runs reported here.)
- Identical 6 failing suites in Release and Debug full runs:
  - `Generator.ShellSmoke`: `--smoke` failed `rc=1`, stderr exact `'TheStars Generator error (reviewSelfChecks): one or more review verification checks failed\n'`.
  - `Infrastructure.D3D11CubemapTests`: `checks=479 failures=8` — 6 `RealSky face deterministic repeat` + 2 `expanded 256 face deterministic repeat`. Seam profiles (`worstProfileRelDiff=0`), flux ratio (`1`), export ref counts, and info queue (`corruption=0 error=0 warning=0`) all passed.
  - `Infrastructure.D3D11GpuTimerTests`: `checks=279 failures=3` Release (`2` Debug) — `rendered pixel output bit-identical with active fake timing brackets vs normal renderer` and `real D3D11 rendered pixels bit-identical with GPU timing enabled vs disabled` (Classic and SoftHdr). `TimingRuntimeAlloc ... allocationsOver200=0 deviceRefDelta=0` passed on both AMD and WARP.
  - `Infrastructure.D3D11NativeSafetyTests`: `checks=172 failures=12 matrixRows=42 matrixRowsFailed=12`. Exact 12 failed rows (`ROW_DONE` detail strings retained in `logs/ctest_cand_full_release.log`): `B02` (`allocs=260 tested=260 escapes=0 nonFailure=0 refLeaks=0 priorCatalogPixelsIdentical=0`), `B03` (`escapes=0 nonFailure=0 refLeaks=0`), `S01` WARP & HARDWARE (`setCatCalls=6 emptyCalls=4 cases=20 badCases=0 priorCatalogPixelsIdenticalAll=0`), `S02` WARP & HARDWARE (`badCases=17`), `S03` WARP & HARDWARE (`cbCases=6 badChecks=6` from pixel-equality check), `S04` WARP & HARDWARE (`badCases=0 ... viewportOk=0 afterRemovalHealthy=1`), `S05` WARP & HARDWARE (`latchAndRecreationErrors=1`). Create factory rollback (`C01–C03`, `19` ordinals) and `D03` debug partial-create info-queue clean rows passed.
  - `Infrastructure.D3D11RendererTests`: `checks=483 failures=3` — all 3 are `FAIL: real catalog repeated render output bit-identical and sequence advances` (the 3 real catalogs); all S4-added checks passed (`0` `FAIL: S4`).
  - `Application.ExportTests`: `checks=158 failures=2` — `FAIL: real repeated export produces bit-identical bytes for all 6 PNGs and recipe JSON` and `FAIL: real no-overwrite refusal leaves all 7 previous files byte-identical` (`C28RealExportSummary ... deterministicRepeat=0 noOverwritePreserved=0`; first-pass face renders all non-background with `28071–35733` px).
- Passing candidate suites include `D3D11StateTests` (`failures=0`, debug layer clean), `D3D11ResourceTests` (incl. new `CreateComputeShader` invalid checks), `Application.BenchmarkRunnerTests`, `CLI.TheStarsBenchmark`, `CLI.TheStarsGenerate`, and `Generator.Version`.
- Candidate adjacent checks (`cand_adjacent.json`): install `rc=0`; external `find_package` consumer cfg/build/run `rc=[0, 0, 0]` exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'` stderr `''` CWD files `[]`; `--version` `[0, 'TheStars Generator 0.1.0\n', '']`; `--smoke` `[1, '', 'TheStars Generator error (reviewSelfChecks): one or more review verification checks failed\n']` (`genSmokeUsesInstallRealSky=False` — failed before session save due to `reviewSelfChecks`); candidate `test_doc_audit.py` `rc=0` (`Ran 9 tests ... OK`).

#### Post-Revert Verification (Clean S1 `40b056b124f95d9ddb822e0ade1e0afdece038c4` Tree)

- Restored `12` tracked candidate files via `git restore --source=HEAD --`, deleted untracked `shaders/StarSplatCompact.compute.hlsl` and generated `StarSplatCompact.compute.{asm,cso,fxc.h}` files. Immediately after restore `git diff --name-only` = `''` and `git status --porcelain` = `''`.
- Clean rebuild (`--target clean` then full build) in `work/build`: Release `rc=0` wall `183.7s` `warningC=0`; Debug `rc=0` wall `141.91s` `warningC=0`.
- Reverted `StarSplat.vert.asm`: slots `172`, non-comment `182`/`164`, byte-identical to baseline asm = `True`; `GpuStarData` `48`-byte assert present and compaction code absent (`gpuStarData48BytesPresent=True`).
- Full CTest post-revert (first run, no retries): Release `rc=0` wall `93.03s` lines `['100% tests passed, 0 tests failed out of 38', 'Total Test time (real) =  92.99 sec']`; Debug `rc=0` wall `204.81s` lines `['100% tests passed, 0 tests failed out of 38', 'Total Test time (real) = 204.78 sec']`.
- Post-revert adjacent (`postrev_adjacent.json`): install `rc=0`; external consumer cfg/build/run `rc=[0, 0, 0]` stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'` stderr `''` CWD files `[]`; `--version` `[0, 'TheStars Generator 0.1.0\n', '']`; `--smoke` `rc=0` exact stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`, `genSmokeUsesInstallRealSky=True`; `docAudit rc=0`.

#### Preservation, Cleanup, and Retained Paths

- Protected manifest `6630` files (all `build/` outside `star-splat-ab/work` and `experiments/s4` — including S1/S2/S3 `experiments/` evidence and prior `optimization-ab`/`windows-msvc` artifacts): verified `missing=0`, `extra=0`, and `0` sha256/size/`mtime_ns` mismatches after C28 backup restore and cleanup. `GATES.md` sha256 `a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456` and size/`mtime_ns` unchanged. `HEAD` = `40b056b124f95d9ddb822e0ade1e0afdece038c4` == `origin/main`; `CMakeLists.txt` sha unchanged and diff empty. Rejected candidate files absent (`StarSplatCompact.compute.hlsl` and `.cso` both absent).
- Real APPDATA exact (`session.json` and `settings.json` sha256/size/`mtime_ns` match baseline snapshot, directory listing exactly `['session.json', 'settings.json']`, `C:\Users\Matt\Documents\TheStars` absent); `_deps` clean at pinned commits.
- Cleanup: removed `work/s4_scratch` and `work/s4_probe`; final `work/` children = `['build']` (verified after removing the finalizer script itself). `__pycache__` and `.pyc` repo-wide = `0`. Retained S4 evidence under `build/star-splat-ab/experiments/s4/` (`362` files total including `cleanup_and_preservation.json`, `70,929,619` bytes at write time).
- Retained under `experiments/s4/`: `baseline/` (`hardware/repeat_{1,2,3}`, `hardware/pixels`, `hardware/noise_summary.json`, `warp/timing`, `warp/pixels`, baseline-vs-S1 compare JSONs, `baseline_meta.json`), `variant/` (`hardware/repeat_{1,2,3}`, `hardware/pixels`, `hardware/noise_summary.json`, `warp/timing`, `warp/pixels`, 4 pixel comparison JSONs), `s4_ab_analysis.json`, `interleaved_ab_analysis.json`, `interleaved_runs_manifest.json`, `upload_measurements.json`, `moving_measurements.json`, `candidate_builds_slots.json`, `s4_candidate_runs_and_tools.json`, candidate focused/full CTest JSONs, `cand_adjacent.json`, `postrev_full_*.json`, `postrev_adjacent.json`, `post_revert_verification.json`, `cleanup_and_preservation.json`, `logs/` (6 full/focused CTest logs), 4 `.asm` listings, `upload_s4_harness.cpp`, and `moving_s4_harness.cpp`.

### Phase 3 Final Audit — Raw Evidence Summary (2026-12-26)

- Full audit report written to `.flybywire/active/2026-12-26_Feature_StarSplatOptimizationAB/AUDIT_REPORT.md` (session remains in `.flybywire/active/` for parent commit/archive). Frozen `GATES.md` not modified (SHA-256 `a3d0af83582e81340196629f4c0313c03fc7e37211bc92bbd823e738df704456` unchanged, size/`mtime_ns` exact). No production files modified (blocking defects found: `0`); no commits, no pushes; `HEAD` = `9ae9f41c56a2c67c73cdb8d1bffa4e6c8b9e1a6d` == `origin/main`.
- Gate Evidence table updated above: `G1`–`G6` all **PASS**; session-level audit verdict **`CONTINUE`**. G6 committed/pushed criterion satisfied by `HEAD == origin/main` at `9ae9f41` for all production/experiment commits; only `PROGRESS_LOG.md` and `AUDIT_REPORT.md` audit deliverables left uncommitted per explicit instruction.
- Cumulative diff `1993eaf..9ae9f41`: 10 files (`+883`/`-6`), only 4 non-`.flybywire` files (`StarSplat.vert.hlsl`, `D3D11Renderer.cpp`, `D3D11RendererTests.cpp`, `CHANGELOG.md`; `+35`/`-6`); public headers and `include/` unchanged; non-`.flybywire` diff `a44a1ec..9ae9f41` empty. S1 `TRIANGLESTRIP` (1 occurrence) + `DrawInstanced(4, ...)` + UVs `(0,0),(1,0),(0,1),(1,1)` and `vertexID >= 4u` verified to cover exact same two triangles; state scope unchanged and tested. S2 (`18` `isfinite` calls == baseline), S3 (48B `GpuStarData` and fxc `$Element Size: 48`), S4 (0 compaction tokens, no CS source, factory ordinals 18), and quarter-res bloom all verified absent; main Release VS fxc slots `172`.
- Main `build/windows-msvc` offline configure with `-DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` `rc=0` (`1.09 s`); Debug & Release builds `rc=0` with `0` compiler warnings; bootstrap `--version` exact on both. Full CTest Release `rc=0` (`100% tests passed, 0 tests failed out of 38`). Full CTest Debug first run `rc=8` (`97% tests passed, 1 tests failed out of 38`) failed only `Generator.FolderDialogSmoke` (UI dialog visibility timeout `2521.28 ms`, `visible_dialog_count=0`); targeted rerun `rc=0` (`1/1`, `Total Test time (real) =  12.56 sec`) and full Debug rerun `rc=0` (**`100% tests passed, 0 tests failed out of 38`**, CTest `Total Test time (real) = 208.99 sec`) both passed. First-run and rerun logs all retained.
- Packages rebuilt to new `build/star-splat-ab/final-packages/` (clean git tree at build time, builder `rc=0` wall `5.74 s`):
  - Binary `TheStarsGenerator-0.1.0-win-x64.zip` SHA-256 `e4a5a361ba73d4d0bd0e8e7baa8ab35e2bb5ba034b8526570e4bff2dcc2deb47` size `63,121,498` B (69 members).
  - Source `TheStars-0.1.0-source.zip` SHA-256 `666e0e9a3f1d711330094e78eee8ca1de6ac7a3edbff6a227effb1f516ab1b0b` size `61,993,023` B (350 members == exact non-active-flybywire tracked set at `9ae9f41`; `350/350` content-identical to git blobs).
  - Sidecars and `SHA256SUMS.txt` verified; new hashes distinct from both historical package sets; historical `build/release/` and `build/optimization-ab/final-packages/` checksums unchanged. Package verification verdict **`PASS`**: extracted `--version`/`--smoke` exact (extracted `RealSky.bin`, `rendererRestoredBitExact=1`, `rotationFrameUploadsAdded=0`), benchmark `--smoke` `16/16`, `--custom` `8/8` consistent passes, `--bloom-intensity 0` `2/2` pass masks correct, packaged `pack` and `validate_catalog.py` pass, external `find_package` consumer exact output, doc links `0` errors (binary `107`, source `157` links), licenses byte-identical, `0` forbidden files after runs, `0` `__pycache__`/`.pyc`, repo `test_doc_audit.py` `rc=0`. Packaged 1440p PNG inspected visually.
- Current runtime verification: fresh main Release `TheStarsBenchmark` 3 AMD repeats (20/120) + WARP all `36/36` `complete=True`; cross-repeat raw SHA `36/36`; pixels **`36/36` bit-identical to pre-S1 `1993eaf` baseline on AMD and `36/36` on WARP** (and `36/36` vs S1 `variant`). Fresh timing gain vs pre-S1 baseline: all36 StarSplat mean `+35.8941%` / total GPU mean `+19.7642%`; 1440p12 StarSplat mean `+36.6932%` / total GPU mean `+19.6969%` — consistent with S1's original accepted A/B (`+35.69%` / `+19.12%`). S2/S3/S4 rejected gains explicitly excluded (S4's compaction `+82.87%` StarSplat speedup NOT claimed).
- Cleanup & preservation: `CMakeCache.txt` restored exact original bytes/`mtime_ns`; `c28-real-export` restored exact; `build/star-splat-ab/work/` (incl. `work/build`) and `audit_scratch` deleted; `build/star-splat-ab/` children = `['audit', 'experiments', 'final-packages']`. Protected manifest `3019` files: **`0` sha/size/`mtime_ns` mismatches, `0` missing, `0` extra** (re-verified after scratch deletion). Real APPDATA exact (`session.json`, `settings.json` only; `Documents/TheStars` absent); `_deps` clean/pinned; `__pycache__`/`.pyc` = `0` repo-wide. Retained evidence in `build/star-splat-ab/audit/`, `experiments/s1`–`s4/`, and `final-packages/`.
