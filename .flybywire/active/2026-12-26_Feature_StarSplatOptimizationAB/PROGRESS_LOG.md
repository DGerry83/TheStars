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
| S3 | Pack GPU star records | Pending | Pending |
| S4 | GPU visibility compaction evaluation | Pending | Pending |

### Gate Evidence

| Gate | Verdict | Raw Evidence |
|---|---|---|
| G1-G6 | PENDING | Experiments not started |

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
