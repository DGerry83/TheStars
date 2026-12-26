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
| S2 | Reduce redundant hot-shader validation | Pending | Pending |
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
