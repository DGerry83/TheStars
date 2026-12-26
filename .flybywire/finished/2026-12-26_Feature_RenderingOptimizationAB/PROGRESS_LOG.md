# Progress Log: Rendering Optimization A/B Program
## Date: 2026-12-26

### Phase 0 — Scope

- User authorized A/B testing and acceptance of performance-enhancing candidates.
- Scope/risk record: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md).

### Phase 1 — Architecture

- Contracts: [PLANNING_WORKSHEET.md](PLANNING_WORKSHEET.md), [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md), [MILESTONES.md](MILESTONES.md).
- Frozen gates: [GATES.md](GATES.md).

### Experiment Ledger

| ID | Change | Baseline / variant result | Verdict |
|---|---|---|---|
| E0 | Baseline + 1440p controls (`--custom` + selectors + `--capture-dir` + `benchmark_pixels.py`) | 36-scenario 1080p/1440p/4K × 50k/400k/500k × Classic/Soft × Legacy/Angular baseline; 3 AMD repeat runs (20 warmup/120 frames) all `complete=true referenceGrade=false`; repeat pixels `36/36` bit-identical across all 3 processes; WARP 36-scenario pixel reference packed; CTest 38/38 Debug & Release | Done (E0 only; E1–E7 not started) |
| E1 | Fold Upscale into SoftComposite (sample half-res blurred bloom directly, remove full-res bloom target/draw/shader) | AMD GPU total SoftHdr mean base `0.692067` ms -> variant `0.632405` ms (mean gain `+9.4032%` across 18 SoftHdr scenarios; 1440p mean `+9.1044%`); pixels Classic `18/18` bit-identical on AMD & WARP, SoftHdr max byte diff `2/255` (mean <= `0.000238`, RMS <= `0.01561` byte units), explained by intermediate R11G11B10 removal; CTest Debug `38/38` (212.02s) and Release `38/38` (101.76s) PASS | Done — **ACCEPT** |
| E2 | Pair blur samples bilinearly (taps (1,2)..(13,14) combined weight/offset, tap 15 unpaired; 17 fetches/px vs 31) | vs E1 baseline: HorizontalBlur gain mean `+43.45%`, VerticalBlur mean `+43.40%`; SoftHdr GPU total mean gain `+12.9989%` (1440p mean `+12.7526%`); Classic pixels `18/18` bit-identical on AMD & WARP, SoftHdr max diff `2/255` (mean <= `0.000058`, RMS <= `0.00763`); CTest Debug `38/38` (205.51s) & Release `38/38` (90.63s) PASS | Done — **ACCEPT** |
| E3 | Precompute frame FOV/sigma/exposure into StarSplat CB (`TanHalfFovY`, `SigmaPixels`, `ExposureScale` at `c4` 64/68/72, 96-byte CB unchanged) | Neutral on E2 baseline: StarSplat GPU pass mean gain `+0.036%` (range `-1.21%` to `+1.07%`), total GPU mean `-0.295%` (no improvement); pixels `0/36` bit-identical from ~1 ULP CPU-vs-GPU `tan`/`exp2` differences (max 3/255, mean <= 0.000313, RMS <= 0.01799). Candidate tests passed (`38/38` Debug & Release); reverted to `ba7002b` (`git diff` empty outside this log), post-revert CTest `38/38` Debug & Release PASS | Done — **REVERT** |
| E4 | Rotate directions during upload (`SetCatalog` Core `RotateDirection`, CB rotation 0) | Neutral GPU timing: StarSplat pass mean gain `-0.46%` (median `+0.04%`), total GPU mean `-0.44%` (no improvement beyond noise); CPU upload slower (`+5.09%` mean 50k, `+5.66%` 400k, `+1.70%` 500k); benchmark pixels `36/36` bit-identical (zero rotation), rotated `RealSky` max `2/255` diff (~`0.0046%` px) from CPU-vs-GPU trig rounding. Candidate CTest `38/38` Debug & Release PASS; reverted to `3a16b80` (`git diff` empty outside this log), post-revert CTest `38/38` Debug & Release PASS | Done — **REVERT** |
| E5 | Precompute magnitude-to-flux during upload (GPU `StarData.Flux` at offset 28 of 48B stride, CPU `std::pow`, remove vertex `pow`) | Neutral/worse GPU timing: StarSplat mean gain `-1.40%` (median `+0.05%`, mean pass `0.3323` -> `0.3355` ms), total GPU mean `-0.89%`; upload mean `+3.60%` 50k / `+5.56%` 400k with overlapping process run means. Pixels AMD `28/36` and WARP `30/36` bit-identical, max diff `1/255` (<=1 px AMD, <=2 px WARP changed, ±1 LSB), visually identical 1440p; candidate CTest `38/38` Debug & Release PASS; reverted to `fb426a4` (`git diff` empty outside this log), post-revert CTest `38/38` PASS | Done — **REVERT** |
| E6 | Rate-limited visible count (`SetMinimumVisibleCountRefreshInterval`, `VisibleCountValid`, generator 250 ms + UI row hidden while stale) | Moving-camera 1440p `Render` CPU mean gain `99.38%` (50k) / `99.60%` (400k) / `99.55%` (500k) incl. refresh spikes; interval mean gain `84.85%` / `95.09%` / `95.43%`; visible-count updates `340/53/43` -> `3.6–3.75` Hz. Pixels AMD & WARP `36/36` bit-identical vs E2, rate-limited 1440p render pixels bit-identical, static GPU timing within noise (StarSplat `+0.10%`, total GPU `-0.24%`); candidate CTest `38/38` Debug & Release PASS; consumer/smoke PASS | Done — **ACCEPT** (uncommitted for parent commit) |
| E7 | Zero-intensity Soft bloom fast path (skip prefilter/blur at `BloomIntensity == 0`, keep `SoftComposite`, active mask `StarSplat`+`Composite`, `--bloom-intensity` custom flag) | Zero-Soft 18-scenario GPU total gain mean `+29.13%` (min `+11.30%`, 1080p `+21.4%` / 1440p `+27.7%` / 4K `+38.3%`), CPU submit `+18.64%` mean, interval `+27.04%` mean, all gains > repeat noise; bloom passes invalid/0 samples. Pixels `18/18` bit-identical before/after on AMD & WARP and `0.0` diff vs Classic star-only; standard 36 nonzero/Classic pixels `36/36` bit-identical and timings within noise. Candidate CTest `38/38` Debug & Release and consumer/smoke PASS | Done — **ACCEPT** (uncommitted for parent commit) |

### Gate Evidence

| Gate | Verdict | Raw Evidence |
|---|---|---|
| G1 | PASS (E0 baseline evidence recorded; frozen `GATES.md` row intentionally left `PENDING`/untouched) | See E0 raw section below: 36 scenarios × 3 AMD repeats (20/120) + WARP pixel reference bundle + lossless `.rgba.zlib`/PNG + `noise_summary.json`; repeat pixels 36/36 bit-identical |
| G4 | E0 scope PASS (program-level G4 remains open for E1–E7) | Full Debug CTest `38/38` (217.77s) and Release CTest `38/38` (98.66s), 0 `warning C` on builds; renderer state/lifetime/zero-alloc suites PASS; external `find_package` consumer and installed benchmark verified; `test_doc_audit.py` 9/9 OK |
| G2, G3, G5 | PENDING (E1–E7 experiments have not begun; E0 only records baseline reference pixels/timings) | `GATES.md` untouched; E1–E7 changes and final commit/push belong to later scopes |

### E0 Phase 0 — Onboarding and Mandatory Disagreement Record (2026-12-26)

#### Onboarding and Capability Raw Facts

| Item | Raw value / result |
|---|---|
| Scope | E0 only (1440p benchmark controls, baseline timings/pixels/noise). No E1–E7 runtime/HLSL work. No commits/pushes. `GATES.md` not edited. |
| `ENVIRONMENT.md` cache | Project root `C:\Users\Matt\source\repos\TheStars` matches CWD; shell Git Bash `/usr/bin/bash`, GNU bash `5.2.37` (`GNU bash, version 5.2.37(1)-release (x86_64-pc-msys)`), chaining `&&`. Cache valid (project root matches and verify probe passed) — no rewrite needed. |
| Single verify probe | `pwd && git status --short --branch` -> `rc=0`, stdout `/c/Users/Matt/source/repos/TheStars` and `## main...origin/main` plus `?? .flybywire/active/` (session folders untracked; baseline code files clean). |
| Baseline commit | `HEAD = 79a006927e3e672f9cfdfe41148d169f76e02c41` (`79a0069 build(release): package TheStars 0.1.0`, parent-committed C41 baseline). |
| Pinned local dependency checkouts | `build/windows-msvc/_deps/imgui-src` HEAD `1ddd7ee13d12cf2663ca175141e38398fab39711`; `build/windows-msvc/_deps/nlohmann_json-src` HEAD `55f93686c01528224f448c19128836e7df245f72`. |
| Build tools / capabilities | VS18 CMake/CTest `4.3.1-msvc1` at `/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/{cmake,ctest}.exe` (not on `PATH`); MSVC `19.51.36248.0` / toolset `14.51.36231`; Python `3.14.0`; `fxc.exe`/`dxc.exe` SDK `10.0.26100.0` (`D:\Windows Kits\10`). AMD hardware D3D11 (`AMD Radeon RX 6750 XT`, driver `32.0.21045.29003`) and WARP available; renderer RTV readback via caller texture + staging `Map` and stdlib Python PNG/zlib available. |
| Scope write access | Write probe file in `.flybywire/active/2026-12-26_Feature_RenderingOptimizationAB/` succeeded (`read == 'ok'`) and was deleted. Workspace `README.md`, `AGENTS.md`, `CORE_PROTOCOLS.md`, contract, `GATES.md`, `MILESTONES.md`, `INVESTIGATION_LOG.md`, `PLANNING_WORKSHEET.md`, `PROGRESS_LOG.md`, `docs/PERFORMANCE.md`, benchmark/runner sources all read. |
| Ignore rule for baseline output | `.gitignore:2` `build/` matches `build/optimization-ab/x` (`git check-ignore -v` confirmed). `build/optimization-ab/` did not exist before E0 (`False`). |
| E0 baseline protection manifest (temporary) | `build/e0_baseline_manifest_tmp.json` recorded sha256/size/`mtime_ns` for `27` files (all files in retained `build/benchmarks`, `build/c28-real-export`, `build/generator-validation`, `build/renderer-validation`, `build/native-audit`, 3 bundled `.bin`, and this session's frozen `GATES.md`) + real APPDATA files. Real APPDATA at E0 start differs from C41 values because external user/parent runs occurred between sessions; E0 baseline values are `session.json` sha256 `43a08b7af9677957cbbfc0cf147bc16e8270297b70ab4840e3c3277f828fe66e` size `1652` `mtime_ns=1798273298328593300`, `settings.json` sha256 `bbd0e9602e736af4b8d0f4e5ec406f9dffe132a232a0b6794d8811529292c43a` size `370` `mtime_ns=1798273298322563700`; `C:\Users\Matt\Documents\TheStars` `exists=False`. E0 runs will keep all APPDATA isolated and verify these exact E0-start values unchanged. |
| Frozen `GATES.md` SHA-256 | `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` (must remain byte-identical at E0 end). |

#### Contract / Reality Items Checked and Matching (No Disagreement)

- Shader build flags: `cmake/shaders.cmake` `add_custom_command` passes `/nologo /WX /O3` — matches `ARCHITECTURE_CONTRACT.md:15` (`fxc /WX /O3`) invariant.
- Offscreen non-vsync measurement setup: `tools/benchmark/main.cpp:53-54,174` `kSyncStrategyName = "offscreen_flush_event_sync"`, `kRenderTargetFormatName = "DXGI_FORMAT_R8G8B8A8_UNORM"`, `vsync=false` documented in `README.md` and `docs/PERFORMANCE.md` — matches `ARCHITECTURE_CONTRACT.md:20`.
- Fixed default camera/settings for standard scenarios: `tools/benchmark/main.cpp:825-828` sets `s.Settings = RenderSettings{}` with only `Bloom`/`SizeMode` overridden and `s.Camera = Camera{}` — matches prompt instruction to keep and document current camera/settings.
- Standard `referenceGrade` formula location: `src/Application/Performance/BenchmarkRunner.cpp:462-467` computes `ReferenceGrade` from `!IsDebugBuild && BuildConfiguration != "Debug" && metadata.Mode == "full" && IsHardware && Complete && scenarios.size() == 32U`; CLI additionally clears on final drain failure (`main.cpp:1024-1029`) and pre-scenario failure (`main.cpp:914`).

#### Disagreements / Ambiguities Submitted for Ruling (`E0-D1`..`E0-D7`)

1. `E0-D1` `referenceGrade` semantics for `--custom` vs `--full` overridden `--warmup`/`--frames` (contract/prompt tension between "preserving existing ... referenceGrade semantics" and "Custom/nonstandard matrices must not claim standard referenceGrade=true").
   - Evidence: `BenchmarkRunner.cpp:462-467` requires `metadata.Mode == "full"` and 32 scenarios but does NOT inspect `scenario.WarmupFrames`/`MeasuredFrames`/`TargetGpuSamples` (fields default 20/120/120 in `BenchmarkRunner.h:68-70` but CLI overwrites them from `cli.Warmup`/`cli.Frames` at `main.cpp:987`). `docs/PERFORMANCE.md:327` explicitly states overriding `--frames`/`--warmup` alone on `--full` does not change `ReferenceGrade` to false. `BenchmarkRunnerTests.cpp:755-816` `TestReferenceGradeRules` tests `"full"`, `"smoke"`, Debug, and non-hardware but has no `"custom"` mode check.
   - Proposal: Add third mode flag `--custom` with report/stdout `mode = "custom"` (`BenchmarkRunner` already copies `metadata.Mode` to `report.Mode` at `BenchmarkRunner.cpp:130` and JSON/CSV/MD/env serialize it). Custom runs always have `referenceGrade = false` (runner `metadata.Mode == "full"` check already returns false for `"custom"`; also explicit CLI guard `if (cli.Custom) report.ReferenceGrade = false;` and unit test in `TestReferenceGradeRules` running 32 hardware Release complete scenarios with `MakeMetadata(true, false, "custom")` asserting `Complete == true && ReferenceGrade == false`). Leave standard `--full` and `--smoke` defaults and existing `ReferenceGrade` formula 100% unchanged (so documented `--frames` override behavior on `--full` is preserved under "preserving existing ... referenceGrade semantics").

2. `E0-D2` Smallest custom matrix selector flags vs fixed 2-mode CLI parsing, pool building, and `BenchmarkCliSmoke` assumptions.
   - Evidence: `main.cpp:47-49` `kUsageLine` lists only `(--full | --smoke)`; `:112` error text `"Missing required --full or --smoke mode and --output-dir."`; `:117` `std::array<bool, 9> seenFlags` (slot 7 = catalog-dir, slot 8 = sync-timeout; `--overwrite` tracked via bool); `:242` `out.Full == out.Smoke` exclusivity; `:252-256` WARP rejected with `--full`; `:928-991` pool/matrix hardcoded (`proc50k` always built, `proc100k`/`proc500k` only `cli.Full`, `bundled400k` always built and count-checked `== 400000` at `:962`; `resolutions` fixed `{1920,1080},{3840,2160}` at `:974`). `tests/BenchmarkCliSmoke.py:62,95,53-54` assumes standard modes map 32->`full` and 16->`smoke`, fixed 1080p/4K resolutions, and exact 4 files in `--output-dir`. `README.md:146-148` and `docs/PERFORMANCE.md:97-99,109,125,139` document exact usage line and modes.
   - Proposal:
     - Extend `kUsageLine` to include `--custom` and new options (update `README.md` and `docs/PERFORMANCE.md` verbatim usage strings and option table rows to match; keep all relative links unchanged for `test_doc_audit.py`).
     - Add `--custom` mode flag (boolean slot) mutually exclusive with `--full` and `--smoke` (exactly one of three required); expand `seenFlags` slots for new value options so duplicates rejected with exit `2` and no directory/files created. Update no-mode error text to `Missing required --full, --smoke, or --custom mode and --output-dir.` (keep all existing error strings for existing flags unchanged — `BenchmarkCliSmoke.py` only asserts `"Usage:" in stderr` and rc `2`).
     - Add four optional comma-separated list selectors valid **only** with `--custom` (using with `--full` or `--smoke` exits `2` so standard matrices are completely untouched):
       - `--resolutions <WxH[,WxH...]>` — default `2560x1440` for custom. Each dimension integer `[64, 8192]`, max `8` entries, duplicates rejected. Input order preserved.
       - `--catalogs <key[,key...]>` — allowed exact keys `proc50k`, `proc100k`, `proc500k`, `bundled400k`; default `proc50k,bundled400k,proc500k` for custom (prompt's 50k/400k/500k). Duplicates or unknown keys rejected exit `2`. Only selected pool entries are generated/loaded, in fixed canonical pool order (`proc50k`, `proc100k`, `proc500k`, `bundled400k` — same order as full matrix filtered to selection). `bundled400k` 400,000-star count check and `--catalog-dir` override apply whenever selected.
       - `--blooms <classic,softhdr>` — exact lowercase tokens `classic`, `softhdr` (matching ID tags at `main.cpp:810`), default `classic,softhdr`, duplicates rejected.
       - `--sizes <legacy,angular>` — exact lowercase tokens `legacy`, `angular` (matching `main.cpp:811`), default `legacy,angular`, duplicates rejected.
     - Scenario loop nesting stays `resolution -> catalog -> bloom -> size` (`main.cpp:978-990`) and calls existing `MakeScenario` unchanged (`:799-841`) -> scenario IDs are standard `<WxH>_<catalogKey>_<bloomTag>_<sizeTag>` and settings/camera/recipe JSON identical to full-matrix scenarios of the same combo. Custom `expectedScenarioCount` = actual selected count. Custom defaults when flags omitted: hardware `warmup=20`, `frames=120`, `budget-ms=30000`; WARP `warmup=5`, `frames=30`, `budget-ms=30000`; `--sync-timeout-ms` default `250` hw / `5000` WARP unchanged. Existing `--overwrite` 4-report-file precheck/write rules unchanged and `TheStarsBenchmark complete: mode=custom scenarios=<c>/<e> referenceGrade=0 outputDir=<dir>` stdout format preserved.
     - Keep pixel files OUT of `--output-dir` (write to separate `--capture-dir` in `E0-D3`) so report `--output-dir` always contains exactly the 4 report files and `BenchmarkCliSmoke.py` standard-mode checks remain valid.

3. `E0-D3` Reference pixel readback format, capture timing hook location, and image/compression/metric format (`G3` max/mean/RMS and bit-identity requirements).
   - Evidence: Benchmark caller RTV is `DXGI_FORMAT_R8G8B8A8_UNORM` (`main.cpp:54,623`), which is 8-bit UNORM (rounds float sub-LSB differences). `SyncScenarioNative` clears the RTV to black at the end of every iteration (`main.cpp:716-718`), so after `runner.Run` returns the RTV contains only cleared black, not a rendered frame. `BenchmarkCallbacks` (`src/Application/Performance/BenchmarkRunner.h:80-90`) has only `PrepareFn`/`RenderFn`/`SyncFn` (no post-scenario callback). Prompt forbids new production test hooks or global state and says "Do not change renderer/HLSL behavior in E0". `GATES.md:11` (`G3`) says "intended-exact paths are bit-identical where practical, numerical differences are quantified on WARP/hardware" without specifying pixel format or numeric difference thresholds. `cmake/shaders.cmake` and renderer support unorm RTV (benchmark) and float RTV (`examples/MinimalD3D11`). WIC encoder exists (`src/Infrastructure/Export/WicImageEncoder.h`) but takes float `ImagePixels` and quantizes to PNG bytes.
   - Proposal:
     - Capture readback from the actual benchmark caller RTV (`DXGI_FORMAT_R8G8B8A8_UNORM`) so reference pixels are exact final-output RGBA bytes from the same RTV format used for timing and matching generator swapchain format (no RTV-format-induced output difference). Document explicitly that pixel metrics measure final `R8G8B8A8_UNORM` output differences (max/mean/RMS in 8-bit byte units and normalized `[0,1]`) and sub-LSB pre-quantization float differences that round to identical 8-bit values yield `bitIdentical = true` at RTV readback. (If parent prefers float32 linear/pre-quantization readback, specify MODIFY — propose `R8G8B8A8_UNORM` as primary caller-visible output metric.)
     - Add `--capture-dir <dir>` opt-in flag valid ONLY with `--custom` (reject with `--full`/`--smoke` exit `2`). Implement capture entirely in benchmark tool target (`tools/benchmark/` — either inside `main.cpp` or a tool-local `benchmark_capture.cpp/.h` added to `TheStarsBenchmark` sources in `CMakeLists.txt:117-120`), using a preallocated staging texture (`D3D11_USAGE_STAGING`, `CPU_ACCESS_READ`, `DXGI_FORMAT_R8G8B8A8_UNORM`, recreated only on size change, RAII `ComPtr` release on all exit paths) and `CopyResource` + `Map(D3D11_MAP_READ)` + row-pitch-aware copy + `Unmap`. Zero edits to `D3D11Renderer`, shaders, public headers, or `BenchmarkRunner` needed for capture.
     - Capture pass runs strictly AFTER `BenchmarkRunner::Run` returns and after the existing final `DrainAllEvents` (`main.cpp:1023`) so staging `Map` and file I/O never occur inside or between timing samples. Per scenario: `PrepareScenarioNative` -> `4` settle iterations (`RenderScenarioNative` + `SyncScenarioNative` leaving cleared black RTV) -> one final `RenderScenarioNative` -> event query `End` + `Flush` + `WaitEventBounded` -> `CopyResource` -> `Map` -> tightly packed RGBA byte copy (`Width*Height*4` bytes) -> `Unmap` -> write `<capture-dir>/<scenarioId>.rgba` raw staging file (fail cleanly with exit `1` on Map/write error; never write partial reference manifest).
     - Add stdlib Python helper `tools/benchmark_pixels.py` with subcommands:
       - `pack --dir <captureDir>`: for each `.rgba` file (width/height known from a small C++-written `capture_index.json` mapping scenario id -> `{width, height}` or filename encoding `WxH`? Proposal: C++ writes `capture_index.json` with `{schemaVersion:1, format:"RGBA8_UNORM", scenarios:[{id,width,height,rawBytes}]}` before/after writing raw files, then Python validates sizes, computes raw RGBA `sha256` and non-background pixel count and channel means, writes lossless `zlib` compressed `<id>.rgba.zlib` and stdlib PNG `<id>.png` (8-bit RGBA lossless PNG for visual inspection), verifies `zlib.decompress` round-trip == raw bytes, writes `pixel_manifest.json` (`sha256` of raw bytes, compressed sha256, byte counts, nonBackgroundPixels, channel means), and deletes uncompressed `.rgba` scratch files. Result: compact retained `.png` images + lossless `.rgba.zlib` arrays + `pixel_manifest.json`.
       - `compare --baseline <dir> --candidate <dir> [--output <json>]`: loads `.rgba.zlib` from both manifests and computes per matching scenario id: `bitIdentical` (raw byte equality), `width`, `height`, `pixelCount`, `changedPixelCount`, `changedPixelFraction`, `maxAbsDiffByte` (max over RGB channels, 0..255), `meanAbsDiffByte` (mean over `N = 3*width*height` RGB channel absolute diffs — alpha excluded from mean/RMS and reported separately as `alphaMaxAbsDiffByte`), `rmsByte` (`sqrt(sum(d^2)/(3*w*h))`), and normalized `[0,1]` equivalents (`/255.0`). Refuses missing/mismatched dimensions cleanly with non-zero exit.
       - `noise --reports <report1.json> [<report2.json> ...] [--output <json>]`: aggregates N repeated benchmark report JSONs for matching scenario IDs and computes for `gpuTotalMs.mean`, `cpuSubmitMs.mean`, `frameIntervalMs.mean`, and each active `passGpu[p].stats.mean`: across-run `mean`, `min`, `max`, run-mean spread `(max-min)/mean` (percent and fraction), sample standard deviation (`ddof=1`, `n>=2`), and relative sample stddev (`stddev/mean`), plus mean of within-run `std` proxy from `(max-min)`? Keep exact: compute within-run mean/median/min/max summaries from each run and across-run distribution of run means — exact formulas stated in JSON `definitions` block so G2 noise-threshold comparisons are mechanical and non-interpretive.
     - This adds Python tests either as new `test_*.py` methods (increases Python count above 131) OR inside `tests/BenchmarkCliSmoke.py` (keeps Python count `131` and CTest `38`). Recommend keeping both counts unchanged (`E0-D7`).

4. `E0-D4` WARP driver policy for `--custom` and WARP pixel baseline cost vs `--full` WARP ban.
   - Evidence: `tools/benchmark/main.cpp:252-256` rejects `--driver warp` with `--full` and `README.md:148` documents "`--driver warp` is allowed only with `--smoke`". `ARCHITECTURE_CONTRACT.md:17` requires pixel comparisons on WARP and hardware, and prompt requires reference pixels usable on WARP and AMD. C40 measured WARP smoke (16 scenarios, `warmup=2`, `frames=6`, i.e. 128 renders total) at `22.266s` wall (~`0.17s` per WARP render average); a 36-scenario WARP run at default 20 warmup + 120 frames (5,040 renders) would take roughly 10–17 minutes.
   - Proposal:
     - Allow `--driver warp` with `--custom` (`mode = "custom"`, `driverRequest = "warp"`, `isHardware = false`, `referenceGrade = false` always). Keep `--full --driver warp` rejection message and exit `2` 100% unchanged (`main.cpp:254`, tested at `BenchmarkCliSmoke.py:209`).
     - Update Markdown non-reference banner parenthetical in `benchmark_io.cpp:646` from `(Debug, smoke, or WARP)` to `(Debug, smoke, WARP, or custom)` (keeps substring `Non-reference report`, which is all `BenchmarkCliSmoke.py:174` asserts; standard non-reference Markdown banner text minor doc update noted in `docs/PERFORMANCE.md:150`).
     - E0 WARP baseline pixel run uses `--custom --driver warp` with the full 36-scenario baseline matrix at explicit `--warmup 2 --frames 4` (`--capture-dir` enabled; 4 settle renders after warmup before each readback so pixel frame is fully settled and independent of the short timing loop). This also writes a complete custom timing report (`complete=true`, `mode="custom"`, `referenceGrade=false`) explicitly labeled non-reference for timing comparisons. Hardware pixel references come from the full 20/120 AMD runs (and are cross-checked for bit-identity across all 3 hardware repeat processes).
     - Ask parent to confirm WARP timing sample counts for pixel-reference run (`2/4` proposed) vs running full 20/120 WARP timing too.

5. `E0-D5` G1 baseline matrix membership (50k/400k/500k vs full-matrix 4 pools and `Legacy`+`Angular`) and repeat count for noise quantification.
   - Evidence: `GATES.md:9` G1 says "1080p, 2560×1440, and 4K for representative catalogs/modes with enough repeated samples"; prompt says "representative 50k/400k/500k catalogs and Classic/Soft HDR"; `INVESTIGATION_LOG.md:16` says "Legacy and Angular where relevant". Standard `--full` uses 4 pool keys (`proc50k`, `proc100k`, `proc500k`, `bundled400k`) at 2 resolutions (`main.cpp:933-975`).
   - Proposal:
     - E0 G1 baseline matrix = `3` resolutions (`1920x1080`, `2560x1440`, `3840x2160`) × `3` catalog pool keys (`proc50k`, `bundled400k`, `proc500k` — prompt's 50k/400k/500k; `proc100k` excluded from G1 baseline set but supported by selector) × `2` blooms (`classic`, `softhdr`) × `2` sizes (`legacy`, `angular`) = **`36` scenarios** per run. All scenarios use unchanged `Camera{}` and `RenderSettings{}` (Bloom/SizeMode overridden per scenario), RTV `DXGI_FORMAT_R8G8B8A8_UNORM`, `offscreen_flush_event_sync` (`eventRingSize=8`, `maxFramesInFlight=2`, `vsync=false`), documented in report JSON and `PROGRESS_LOG.md`.
     - AMD hardware timing baseline: **3 independent process repeat runs** with `--custom --driver hardware --warmup 20 --frames 120 --budget-ms 30000` (defaults) into `build/optimization-ab/baseline/hardware/repeat_1/`, `repeat_2/`, `repeat_3/` — each also passing `--capture-dir` to a temporary uncompressed capture staging dir (or `--capture-dir` per repeat under `build/optimization-ab/work/captures/hw_repeat_N/` before packing).
     - Pixel reference retention: pack repeat 1 pixels into `build/optimization-ab/baseline/hardware/pixels/` (lossless `.rgba.zlib`, `.png`, `pixel_manifest.json`), and compare repeat 2 and repeat 3 raw pixel SHA-256s against repeat 1 for every scenario (`36/36` bit-identical expected on fixed camera/catalog — if any scenario differs across repeats, report exact sha/counts raw and flag concern rather than claiming bit-identity). Pack WARP capture into `build/optimization-ab/baseline/warp/pixels/` with its short WARP timing report retained in `build/optimization-ab/baseline/warp/timing/`.
     - Noise summary: `build/optimization-ab/baseline/noise_summary.json` computed by `tools/benchmark_pixels.py noise` over the 3 hardware repeat reports (`gpuTotalMs.mean`, `cpuSubmitMs.mean`, `frameIntervalMs.mean`, active `passGpu[p]` means: across-run mean/min/max, `(max-min)/mean`, sample stddev `ddof=1`, relative sample stddev). Also record a separate `build/optimization-ab/baseline/reproduction/` folder holding pre-change and post-change standard `--full` (Release hardware 32 scenarios, `mode="full"`, `referenceGrade=true`) and `--smoke` hardware (16, `referenceGrade=false`) and `--smoke` WARP (16, `referenceGrade=false`) runs into fresh subdirs proving standard scenario counts/semantics/IDs/settings unchanged before vs after edits (with exact commands/exit codes/hashes recorded in `PROGRESS_LOG.md`; full retained `build/benchmarks/` C38 files never touched).

6. `E0-D6` Downstream contract gap (flagged for E1/E7/E6 rulings, NOT changed in E0): SoftHdr pass-mask assumptions in `BenchmarkRunner` and `D3D11GpuTimer` vs contract folded/inactive pass invariant; E6 moving-camera milestone text vs E0 fixed-camera instruction.
   - Evidence:
     - `src/Application/Performance/BenchmarkRunner.cpp:59-67` `ExpectedPassActive` returns `true` for all 6 passes whenever `scenario.Bloom == SoftHdr` (`passIndex < kPassCount`), and `:376-381` sets `PassGpu[p].Valid` true only when sample count equals `GpuTotalMs.Count`, and `:394-405` sets `passesComplete = false` if an expected-active pass is invalid OR an expected-inactive pass collected any samples (`res.StopReason` becomes `"pass_mask_incomplete"` at `:419` and scenario/report `complete=false` if not matching). `docs/PERFORMANCE.md:35,216` documents this exact rule. `D3D11GpuTimer` active mask also keys only on `BloomMode` (`docs/PERFORMANCE.md:35`: "SoftHdr active mask = all 6 passes regardless of BloomIntensity").
     - `ARCHITECTURE_CONTRACT.md:10,18` says "Preserve current public behavior except documented performance-policy improvements and intentionally folded/inactive pass reporting" and "Inactive/unsupported/invalid passes are never reported as measured zero-cost work". E1 folds `Upscale` into `Composite` (pass index `4`, `RenderPass::Upscale`) and E7 skips bloom work at zero intensity — under current `BenchmarkRunner` rules those SoftHdr scenarios would FAIL `passesComplete` (`pass_mask_incomplete`) unless later experiment scopes update pass-active policy in runner/timer. Also E0 baseline SoftHdr pass-mean baselines include `passGpu[4]` (`Upscale`), which disappears as a separate measured pass after E1.
     - `MILESTONES.md:10` lists "Moving-camera CPU" for milestone 4 / E6 while prompt explicitly instructs E0 "Keep current camera/settings and document them".
   - Proposal:
     - E0 leaves `BenchmarkRunner` pass-mask logic, `D3D11GpuTimer`, renderer, and public statistics headers completely untouched. Baseline JSONs retain full current `passGpu` 6-entry distributions (`expectedActive`, `valid`, `stats`, raw `passGpuMs` arrays) and `gpuTotalMs` so E1/E7 can compare `gpuTotalMs` directly and per-pass stats for passes still measured with explicit mask-policy notes.
     - Record this as a documented downstream requirement for E1/E7 experiment contracts (their scopes must explicitly add a pass-mask/policy expectation for folded/disabled passes so inactive passes report `expectedActive=false` / `PassGpuTimeValid=false` with `0` samples rather than failing `pass_mask_incomplete` or reporting fake `0 ms` measured work). Do not pre-implement pass-mask hooks in E0.
     - Keep E0 camera fixed at `Camera{}` (no camera-motion control added in E0); E6 moving-camera CPU controls deferred to E6 scope ruling. Ask parent to confirm this boundary.

7. `E0-D7` Frozen `GATES.md` `Verdict`/`PENDING` columns and `PROGRESS_LOG.md` gate/ledger rows, test placement keeping CTest `38` and Python `131` counts, and CTest `ExportTests` mtime preservation + isolated build tree retention.
   - Evidence:
     - `GATES.md:5,7-13` states it is frozen with `Verdict` column `PENDING` and all `PENDING` values; `G2`/`G3`/`G5` explicitly cover E1–E7 and final program completion (`GATES.md:10-13`), so E0 cannot satisfy program G2/G3/G5. Prompt says record raw evidence/gate evidence in `PROGRESS_LOG.md` and do not edit `GATES.md`. Session `PROGRESS_LOG.md:14-31` has `Experiment Ledger` E0 row (`Pending | Pending`) and `Gate Evidence` row (`G1-G5 | PENDING | Experiments not started`).
     - Existing test registration: CTest count is `38`; `Python.Smoke` runs `python -m unittest discover` (currently `131` tests; `docs/VALIDATION.md:70` states historical count `Ran 131 tests`); `CLI.TheStarsBenchmark` (`tests/CMakeLists.txt:371-378`) runs `tests/BenchmarkCliSmoke.py` with `TIMEOUT 360` and `RUN_SERIAL TRUE`. `tests/Application.Tests/BenchmarkRunnerTests.cpp` `TestReferenceGradeRules` already tests `ReferenceGrade` modes and runs in existing CTest `Application.BenchmarkRunnerTests` (keeping CTest count `38`).
     - Full CTest from an isolated build tree under repo source (`build/optimization-ab/work/build`) has `THESTARS_SOURCE_DIR` = repo root, so `ExportTests` (`tests/Application.Tests/ExportTests.cpp:782`) rewrites the 7 files in `build/c28-real-export` byte-identically but advances `mtime_ns` (C40 previously restored `mtime_ns` via `os.utime`).
   - Proposal:
     - Leave `GATES.md` byte-identical (verify sha256 `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` at end). In session `PROGRESS_LOG.md`, update `Experiment Ledger` E0 row to `Done` with raw baseline summary once verified, and replace/augment `Gate Evidence` table with explicit per-gate rows: `G1` -> `PASS` with E0 raw baseline/noise/pixel bundle evidence (noting frozen `GATES.md` row remains `PENDING` by design), `G4` -> `E0 scope PASS (program G4 remains open for E1-E7)` with Debug/Release CTest 38/38 + state/lifetime/consumer results, and `G2`/`G3`/`G5` kept `PENDING` (note `G3` E0 baseline reference portion recorded as baseline evidence only — do not claim E1–E7 pixel acceptance criteria satisfied). Parent can MODIFY exact verdict labels if different text desired.
     - Keep CTest count = `38` and Python unittest discovery count = `131` unchanged:
       - Put C++ `ReferenceGrade` custom-mode check in existing `BenchmarkRunnerTests.cpp` `TestReferenceGradeRules` (existing CTest `Application.BenchmarkRunnerTests`).
       - Put custom CLI usage/validation checks (invalid selector combinations, `--custom` + `--full` conflict, selectors with `--full` rejected, duplicate flags/selectors, out-of-range resolutions, `--full --driver warp` still exit `2`) and small fast runtime checks (hardware `--custom` at tiny `256x144` subset with `--capture-dir` verifying packed output after helper pack, plus small WARP `--custom` pixel capture on `160x96` 1–2 scenarios — total added runtime < 10–15s, well inside `TIMEOUT 360`) and pure Python pixel pack/compare/noise unit tests into `tests/BenchmarkCliSmoke.py` (or a separate Python test module invoked by `BenchmarkCliSmoke.py` via subprocess/runpy so unittest discovery count stays `131` and `CLI.TheStarsBenchmark` remains one CTest test). Pure Python math unit tests run deterministically on small synthetic byte arrays without needing GPU.
     - After both full CTest Debug and Release runs in isolated `build/optimization-ab/work/build`, verify the 7 `build/c28-real-export` files have identical sha256 to baseline and restore exact baseline `atime_ns`/`mtime_ns` via `os.utime` (same procedure C40 used and documented in `docs/VALIDATION.md:243`), then verify all `27` manifest files have `0` sha256/size/`mtime_ns` mismatches and real APPDATA matches E0-start values exactly.
     - Isolated build tree: configure with offline overrides `-DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=<repo>/build/windows-msvc/_deps/nlohmann_json-src -DFETCHCONTENT_SOURCE_DIR_IMGUI=<repo>/build/windows-msvc/_deps/imgui-src` at `build/optimization-ab/work/build`. Proposal: keep this isolated build tree on disk (inside git-ignored `build/optimization-ab/work/build`) so E1–E7 sequential scopes can incrementally rebuild quickly, while deleting all uncompressed `.rgba` staging files, pre-change/post-change temp scratch outputs not part of retained baseline, and restoring all protected mtimes — record exact kept vs deleted paths in `PROGRESS_LOG.md`. Parent can rule to delete the build tree too.

#### Phase 0 State

- No code, build script, test, shader, or documentation files modified for implementation yet. Only temporary `build/e0_baseline_manifest_tmp.json` (git-ignored, to be deleted after final preservation verification) and this `PROGRESS_LOG.md` append exist from E0.
- `GATES.md` SHA-256 still `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`. Paused at Phase 0 checkpoint per mandatory ruling instruction; awaiting parent `ACCEPT` / `REJECT` / `MODIFY` on `E0-D1`..`E0-D7`.


### E0 Phase 0 Parent Rulings

| ID | Ruling | Instruction |
|---|---|---|
| E0-D1 | ACCEPT | Add custom mode with referenceGrade always false and preserve standard full/smoke behavior. |
| E0-D2 | ACCEPT | Use bounded custom resolution/catalog/bloom/size lists, custom-only capture-dir, and existing scenario construction/order. |
| E0-D3 | ACCEPT | Capture actual caller-visible RGBA8 output after bounded settle/sync; use stdlib lossless raw/pixel manifests and exact noise/diff formulas. |
| E0-D4 | ACCEPT | Allow WARP custom runs with non-reference reporting and reduced WARP frame counts; retain full+WARP rejection. |
| E0-D5 | ACCEPT | Use the 36-scenario baseline matrix, three hardware repeats, cross-repeat pixel hashes, WARP references, and standard-mode reproduction evidence. |
| E0-D6 | ACCEPT | Leave timer/runner/camera behavior unchanged in E0; later E1/E7 must update active-pass expectations explicitly and E6 owns moving-camera coverage. |
| E0-D7 | ACCEPT | Keep frozen GATES unchanged, use existing tests for added checks, preserve all artifacts/user state, and retain the ignored work tree only until the final experiment cleanup. |

### E0 Implementation and Raw Verification Evidence (2026-12-26)

- Rulings `E0-D1`..`E0-D7` all `ACCEPT` (parent appended ruling record above before implementation). Implemented E0 only. No E1–E7 changes, no renderer/HLSL edits, no `src/` or `include/` edits, no new production hooks or global state, no commits/pushes, `GATES.md` byte-identical.

| Source file changed/added | Size (bytes) | SHA-256 |
|---|---:|---|
| `CMakeLists.txt` | 5,699 | `807ee99f53a36d8051bca159764f467121d0db59860b2211c1e7eddf83b2d47c` |
| `README.md` | 37,125 | `7c516be4d9267712eec226878d6cbfdbf9c3ed5a4d63af474c2c52568d836cf1` |
| `docs/PERFORMANCE.md` | 69,492 | `6be28c0ab4146ee49d2f394aafec0401ef48fc47371ff93ccadc321daf58886e` |
| `tests/Application.Tests/BenchmarkRunnerTests.cpp` | 38,463 | `bb9f255dfccc1fbe984580a5c2c7c51fc79bbd53fb8ced9a00c6288cf6294143` |
| `tests/BenchmarkCliSmoke.py` | 33,431 | `708b04db36b62af2208a2814ca2ac112f8be9e0e9e02e6a447b5dce2a05107aa` |
| `tools/benchmark/benchmark_io.cpp` | 32,106 | `f4c77b83e965a91497f67eb1e9270a203ce834647434b750ab68082d867fac8f` |
| `tools/benchmark/main.cpp` | 49,527 | `e88bb6a3495aeca728ac4ceb08db67ee4ca2c706ec2455e20ab500b6e0d02510` |
| `tools/benchmark/benchmark_capture.cpp` | 10,290 | `f299f51837baf8ecc2c55f30308ffc97ea4e7f77b81d72902ec12e28f8c8ce07` |
| `tools/benchmark/benchmark_capture.h` | 880 | `5e93ec2704274d24f7971c4da0f878891f54b743748ac62077b36f5abfaa8cee` |
| `tools/benchmark_pixels.py` | 16,015 | `261eb9db910682a3701b0a9d5b3be0c7ddb2ba66064ab0d99f5afdd109a9d1fb` |

#### Exact CLI and Capture Design Implemented (per rulings)

- Usage line (verified verbatim equal to `README.md` and `docs/PERFORMANCE.md` occurrences and `--help` stderr line 2 after stripping `Usage: ` prefix; `--help` exit `2`, line 1 `TheStarsBenchmark benchmark CLI help`, stdout `''`):

```text
TheStarsBenchmark (--full | --smoke | --custom) --output-dir <dir> [--driver hardware|warp] [--warmup N] [--frames N] [--budget-ms N] [--sync-timeout-ms N] [--catalog-dir <dir>] [--capture-dir <dir>] [--resolutions <WxH[,WxH...]>] [--catalogs <keys>] [--blooms <modes>] [--sizes <modes>] [--overwrite]
```

- `mode="custom"` for all `--custom` runs; `referenceGrade=false` for all `--custom` runs (unit-tested in `BenchmarkRunnerTests` and live-verified on 36-scenario hardware runs, 32-scenario-equivalent formula, WARP runs, and installed binary). Standard `--full`/`--smoke` parser defaults, pool construction, matrices, error strings (`--full --driver warp` exact string), and `ReferenceGrade` formula unchanged.
- `--custom` selectors (rejected with exit `2` on `--full`/`--smoke`): `--resolutions` (default `2560x1440`, dims `[64,8192]`, max 8 unique), `--catalogs` (canonical pool order filtered to selection; default `proc50k,proc500k,bundled400k` pool order), `--blooms` (default both), `--sizes` (default both). Custom defaults: hw `warmup=20,frames=120,budget-ms=30000`, WARP `warmup=5,frames=30,budget-ms=30000`; sync timeout `250` hw / `5000` WARP.
- `--capture-dir` (custom-only): prechecks all target raw `.rgba` and `capture_index.json` for overwrite refusal before writing anything; capture runs AFTER timing `BenchmarkRunner::Run` and report write and `complete` check so no Map/I/O affects timing samples. Per scenario: size-match target + `ResizeTarget` on size change + `SetCatalog` on catalog pointer change, then 4 settle frames + 1 final capture frame each preceded by `ClearRenderTargetView` black and followed by event `End`/`Flush`/bounded `GetData(DONOTFLUSH)` wait; `CopyResource` into preallocated-per-size `D3D11_USAGE_STAGING` `CPU_ACCESS_READ` `R8G8B8A8_UNORM` texture; `Map(D3D11_MAP_READ)` row-pitch copy to tightly packed `W*H*4` RGBA; `Unmap`; `WriteAtomic` raw file. RAII `ComPtr` ownership, no global state. Capture staging code lives only in `tools/benchmark/benchmark_capture.cpp/.h` added to `TheStarsBenchmark` CMake target.
- `tools/benchmark_pixels.py` (Python 3.11+ stdlib only): `pack` (writes lossless `.rgba.zlib` and filter-0 RGBA PNG + `pixel_manifest.json`, verifies on-disk `zlib.decompress` round-trip before deleting raw `.rgba` scratch), `compare` (verifies manifest SHA-256s; exact RGB max/mean/RMS formulas over `N=3*W*H` and `/255` normalized + alpha max diff; full definitions in JSON), `noise` (across-repeat run-value distributions with `ddof=1` sample stddev and exact formulas embedded in JSON).

#### Build and Test Results (isolated offline tree `build/optimization-ab/work/build`)

| Step | rc | Wall (s) | warnings C | errors | Summary |
|---|---:|---:|---:|---:|---|
| Pre-change offline configure (`windows-msvc` preset + `FETCHCONTENT_FULLY_DISCONNECTED=ON` + local `_deps` overrides) | 0 | 4.13 | 0 | 0 | isolated build tree configured at baseline `79a0069` before source edits |
| Pre-change Release `TheStarsBenchmark` build | 0 | 35.06 | 0 | 0 | pre-change executable used for pre-change reproduction runs |
| `build_debug_all` | 0 | 5.13 | 0 | 0 | full target build after E0 source edits (re-ran after fixing `TheStars::Error` qualification in `benchmark_capture.cpp`; first attempt failed with C4430 on that one missing namespace qualification and was fixed cleanly) |
| `build_release_all` | 0 | 45.70 | 0 | 0 | full target build after E0 source edits (re-ran after fixing `TheStars::Error` qualification in `benchmark_capture.cpp`; first attempt failed with C4430 on that one missing namespace qualification and was fixed cleanly) |
| Focused Debug CTest `-R "BenchmarkRunnerTests\|CLI.TheStarsBenchmark"` | 0 | 72.22 (total) | — | — | `2/2` PASS (`Application.BenchmarkRunnerTests` 0.02s, `CLI.TheStarsBenchmark` 72.19s) |
| Focused Release CTest same filter | 0 | 27.81 (total) | — | — | `2/2` PASS (`BenchmarkRunnerTests` 0.02s, `CLI.TheStarsBenchmark` 27.79s) |
| Full CTest `ctest_Debug` | 0 | 217.77 | — | — | `38/38` PASS, summary `['100', '0', '38']`; JUnit `testsByName` all `PASS` |
| Full CTest `ctest_Release` | 0 | 98.66 | — | — | `38/38` PASS, summary `['100', '0', '38']`; JUnit `testsByName` all `PASS` |

- `ctest -N` total test count = `38` (unchanged). Python unittest discovery count = `131` (`Ran 131 tests` `OK`, unchanged — verified both inside `Python.Smoke` CTest Debug & Release and standalone `python -B` discovery).
- Direct `BenchmarkRunnerTests.exe` run after edits: `BenchmarkRunnerTests: checks=92 failures=0` (was 91 before +1 new custom `ReferenceGrade` check).
- `python -B tests/Python.Tests/test_doc_audit.py`: `Ran 9 tests ... OK` (`rc=0`, 9/9).
- `CLI.TheStarsBenchmark` extended checks inside `tests/BenchmarkCliSmoke.py` (original standard checks untouched and passing): 28 custom usage cases (rc=2, `Usage:` on stderr, no files/dirs created), synthetic pixel pack/compare/noise math exact assertions, lossless PNG CRC/decode pixel equality checks, live hardware 1440p custom capture+pack, capture overwrite refusal rc=1 preserving existing files, 3-resolution custom order check, WARP custom bundled-400k capture pack, isolated APPDATA and CWD `0` files created. (First Debug focused run caught a test-side expected-list typo in the fake-noise tuple assertion; fixed test expectation only — product code unchanged — then both configs passed.)

#### Fix Validation Sub-Phase 1 & 5 — Standard Mode Reproduction (Pre vs Post Edits, Fresh Output Dirs, Isolated APPDATA/CWD)

| Run | Pre wall (s) / post wall (s) | Pre stdout / post stdout |
|---|---|---|
| `full_hw` (pre vs post commands identical) | 7.11 / 7.34 | `TheStarsBenchmark complete: mode=full scenarios=32/32 referenceGrade=1 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\reproduction\pre_change\full_hw` / `TheStarsBenchmark complete: mode=full scenarios=32/32 referenceGrade=1 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\reproduction\post_change\full_hw` |
| `smoke_hw` (pre vs post commands identical) | 1.15 / 1.13 | `TheStarsBenchmark complete: mode=smoke scenarios=16/16 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\reproduction\pre_change\smoke_hw` / `TheStarsBenchmark complete: mode=smoke scenarios=16/16 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\reproduction\post_change\smoke_hw` |
| `smoke_warp` (pre vs post commands identical) | 23.87 / 22.52 | `TheStarsBenchmark complete: mode=smoke scenarios=16/16 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\reproduction\pre_change\smoke_warp` / `TheStarsBenchmark complete: mode=smoke scenarios=16/16 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\reproduction\post_change\smoke_warp` |

Exact reproduction command templates (exe path = `<isolated-build>/Release/TheStarsBenchmark.exe` pre-change vs post-change build of that tree):
- `TheStarsBenchmark.exe --full --driver hardware --output-dir <reproduction/{pre_change,post_change}/full_hw>`
- `TheStarsBenchmark.exe --smoke --driver hardware --output-dir <reproduction/{pre_change,post_change}/smoke_hw>`
- `TheStarsBenchmark.exe --smoke --driver warp --output-dir <reproduction/{pre_change,post_change}/smoke_warp>`

Semantic comparison table (computed from retained `reproduction/pre_change/` and `reproduction/post_change/` JSONs):

| Case | pre mode/refGrade/count | post mode/refGrade/count | scenarioCount | topKeys / envKeys / scenarioKeys equal | measurement equal | scenario IDs equal | settings/camera/recipe/frames equal | environment.config equal |
|---|---|---|---:|---|---|---|---|---|
| `full_hw` | `full` / `True` / 32 | `full` / `True` / 32 | 32 | True / True / True | True | True | True | True |
| `smoke_hw` | `smoke` / `False` / 16 | `smoke` / `False` / 16 | 16 | True / True / True | True | True | True | True |
| `smoke_warp` | `smoke` / `False` / 16 | `smoke` / `False` / 16 | 16 | True / True / True | True | True | True | True |

#### Exact Baseline Commands, Dimensions, Settings, Sample Counts, and Wall Times

- AMD hardware repeats `i` in `{1,2,3}` (run in isolated external CWD with isolated `APPDATA`, all `THESTARS_*` env vars removed):

```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:/Users/Matt/source/repos/TheStars/build/optimization-ab/work/raw_pixels/hw_repeat_<i> --output-dir C:/Users/Matt/source/repos/TheStars/build/optimization-ab/baseline/hardware/repeat_<i>
```

- WARP baseline pixel run:

```bash
['C:\\Users\\Matt\\source\\repos\\TheStars\\build\\optimization-ab\\work\\build\\Release\\TheStarsBenchmark.exe', '--custom', '--driver', 'warp', '--resolutions', '1920x1080,2560x1440,3840x2160', '--catalogs', 'proc50k,bundled400k,proc500k', '--blooms', 'classic,softhdr', '--sizes', 'legacy,angular', '--warmup', '2', '--frames', '4', '--budget-ms', '30000', '--capture-dir', 'C:\\Users\\Matt\\source\\repos\\TheStars\\build\\optimization-ab\\work\\raw_pixels\\warp', '--output-dir', 'C:\\Users\\Matt\\source\\repos\\TheStars\\build\\optimization-ab\\baseline\\warp\\timing']
```

| Baseline run | rc | Wall (s) | stdout verbatim | `complete` | `referenceGrade` | scenarios | captured `.rgba` count | isolated APPDATA / CWD files created |
|---|---:|---:|---|---|---|---:|---:|---|
| `hw_baseline_repeat_1` | 0 | 11.29 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\hardware\repeat_1` | True | False | 36 | 36 | 0 / 0 |
| `hw_baseline_repeat_2` | 0 | 11.21 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\hardware\repeat_2` | True | False | 36 | 36 | 0 / 0 |
| `hw_baseline_repeat_3` | 0 | 11.38 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\hardware\repeat_3` | True | False | 36 | 36 | 0 / 0 |
| WARP baseline | 0 | 74.74 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\baseline\warp\timing` | True | False | 36 | 36 | 0 / 0 |

- Fixed camera in every baseline scenario (JSON `camera`): `{"right": [1, 0, 0], "up": [0, 1, 0], "forward": [0, 0, 1], "verticalFovRadians": 1.0471975803375244, "verticalFovDegrees": 60.000001669652114}`. Render settings example for scenario 0 (all scenarios share defaults except `Bloom`/`SizeMode` per row): `{"exposure": 3, "sizeMode": "Legacy", "angularSigma": 1, "legacyPixelSigma": 0.5, "bloomThreshold": 0.07999999821186066, "bloomIntensity": 0.5, "bloomMode": "Classic", "tonemapping": "ACES", "output": "Srgb", "extinctionPreview": 0, "dimmingPreview": 0}`.
- Measurement/sync block values: `syncStrategy=offscreen_flush_event_sync`, `eventRingSize=8`, `maxFramesInFlight=2`, `maxEventWaitMs=250` (hardware), `vsync=False`, `renderTargetFormat=DXGI_FORMAT_R8G8B8A8_UNORM`. Hardware GPU `AMD Radeon RX 6750 XT` driver `32.0.21045.29003`, build `Release`, compiler `MSVC 1951 (195136248)`.
- Cross-check of custom scenario definitions against standard full reproduction report: `24` overlapping scenario IDs (1080p/4K for 50k/500k/bundled400k that share ID format — 1080p and 4K subset of the 36) have byte-equal `renderSettings`, `camera`, `recipe`, `bloomMode`, `starSizeMode`, `catalogKey`, `catalogStarCount` (`customSettingsCameraRecipeEqualToFull=True`). 1440p rows have identical construction with `2560x1440` dimensions.

#### Baseline Timing and Repeat Noise Distributions (AMD Hardware, 3 Repeats of 20 Warmup / 120 Measured Frames)

- All values below are per-scenario summary means from each report (`gpuTotalMs.mean` GPU ms; run values shown as run1/run2/run3 in ms) and noise stats from `tools/benchmark_pixels.py noise` (`relativeSampleStddev` = sample stddev `ddof=1` of the 3 run means / mean of run means).

| Scenario ID | GPU total run1/run2/run3 (ms) | GPU mean of run means (ms) | GPU relSD % | StarSplat mean (ms) | Composite mean (ms) | BloomPrefilter mean (ms, Soft only) |
|---|---|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_classic_legacy` | 0.1209 / 0.1708 / 0.1745 | 0.1554 | 19.271 | 0.0622 | 0.0833 | n/a (Classic) |
| `1920x1080_proc50k_classic_angular` | 0.1171 / 0.1185 / 0.1171 | 0.1175 | 0.707 | 0.0457 | 0.0626 | n/a (Classic) |
| `1920x1080_proc50k_softhdr_legacy` | 0.2224 / 0.2234 / 0.2257 | 0.2238 | 0.746 | 0.0460 | 0.0303 | 0.0176 |
| `1920x1080_proc50k_softhdr_angular` | 0.2209 / 0.2213 / 0.2221 | 0.2215 | 0.260 | 0.0457 | 0.0304 | 0.0179 |
| `1920x1080_proc500k_classic_legacy` | 0.6075 / 0.6103 / 0.6067 | 0.6081 | 0.309 | 0.5335 | 0.0651 | n/a (Classic) |
| `1920x1080_proc500k_classic_angular` | 0.6095 / 0.6077 / 0.6066 | 0.6079 | 0.242 | 0.5333 | 0.0649 | n/a (Classic) |
| `1920x1080_proc500k_softhdr_legacy` | 0.7181 / 0.7216 / 0.7181 | 0.7193 | 0.284 | 0.5340 | 0.0297 | 0.0219 |
| `1920x1080_proc500k_softhdr_angular` | 0.7164 / 0.7207 / 0.7187 | 0.7186 | 0.300 | 0.5340 | 0.0297 | 0.0196 |
| `1920x1080_bundled400k_classic_legacy` | 0.5008 / 0.4994 / 0.5004 | 0.5002 | 0.148 | 0.4245 | 0.0658 | n/a (Classic) |
| `1920x1080_bundled400k_classic_angular` | 0.4995 / 0.5015 / 0.5008 | 0.5006 | 0.203 | 0.4249 | 0.0663 | n/a (Classic) |
| `1920x1080_bundled400k_softhdr_legacy` | 0.6034 / 0.6034 / 0.6050 | 0.6039 | 0.157 | 0.4252 | 0.0300 | 0.0209 |
| `1920x1080_bundled400k_softhdr_angular` | 0.6037 / 0.6028 / 0.6039 | 0.6034 | 0.093 | 0.4252 | 0.0303 | 0.0194 |
| `2560x1440_proc50k_classic_legacy` | 0.1708 / 0.1709 / 0.1757 | 0.1725 | 1.610 | 0.0435 | 0.1144 | n/a (Classic) |
| `2560x1440_proc50k_classic_angular` | 0.1631 / 0.1630 / 0.1659 | 0.1640 | 1.013 | 0.0401 | 0.1089 | n/a (Classic) |
| `2560x1440_proc50k_softhdr_legacy` | 0.3360 / 0.3355 / 0.3379 | 0.3364 | 0.385 | 0.0391 | 0.0528 | 0.0304 |
| `2560x1440_proc50k_softhdr_angular` | 0.3373 / 0.3360 / 0.3363 | 0.3365 | 0.199 | 0.0392 | 0.0527 | 0.0303 |
| `2560x1440_proc500k_classic_legacy` | 0.6549 / 0.6563 / 0.6574 | 0.6562 | 0.193 | 0.5300 | 0.1130 | n/a (Classic) |
| `2560x1440_proc500k_classic_angular` | 0.6566 / 0.6532 / 0.6564 | 0.6554 | 0.290 | 0.5299 | 0.1123 | n/a (Classic) |
| `2560x1440_proc500k_softhdr_legacy` | 0.8229 / 0.8219 / 0.8225 | 0.8224 | 0.057 | 0.5298 | 0.0507 | 0.0308 |
| `2560x1440_proc500k_softhdr_angular` | 0.8210 / 0.8226 / 0.8233 | 0.8223 | 0.140 | 0.5298 | 0.0508 | 0.0305 |
| `2560x1440_bundled400k_classic_legacy` | 0.5466 / 0.5462 / 0.5455 | 0.5461 | 0.105 | 0.4205 | 0.1116 | n/a (Classic) |
| `2560x1440_bundled400k_classic_angular` | 0.5466 / 0.5446 / 0.5435 | 0.5449 | 0.283 | 0.4207 | 0.1104 | n/a (Classic) |
| `2560x1440_bundled400k_softhdr_legacy` | 0.7234 / 0.7186 / 0.7170 | 0.7197 | 0.461 | 0.4187 | 0.0529 | 0.0337 |
| `2560x1440_bundled400k_softhdr_angular` | 0.7216 / 0.7191 / 0.7196 | 0.7201 | 0.187 | 0.4186 | 0.0531 | 0.0340 |
| `3840x2160_proc50k_classic_legacy` | 0.2931 / 0.2921 / 0.2921 | 0.2924 | 0.195 | 0.0418 | 0.2372 | n/a (Classic) |
| `3840x2160_proc50k_classic_angular` | 0.2923 / 0.2923 / 0.2922 | 0.2923 | 0.009 | 0.0418 | 0.2370 | n/a (Classic) |
| `3840x2160_proc50k_softhdr_legacy` | 0.6384 / 0.6396 / 0.6400 | 0.6393 | 0.125 | 0.0418 | 0.1106 | 0.0593 |
| `3840x2160_proc50k_softhdr_angular` | 0.6416 / 0.6420 / 0.6379 | 0.6405 | 0.350 | 0.0418 | 0.1121 | 0.0589 |
| `3840x2160_proc500k_classic_legacy` | 0.7848 / 0.7836 / 0.7849 | 0.7844 | 0.086 | 0.5299 | 0.2413 | n/a (Classic) |
| `3840x2160_proc500k_classic_angular` | 0.7836 / 0.7859 / 0.7838 | 0.7844 | 0.163 | 0.5300 | 0.2413 | n/a (Classic) |
| `3840x2160_proc500k_softhdr_legacy` | 1.1313 / 1.1320 / 1.1328 | 1.1320 | 0.067 | 0.5299 | 0.1114 | 0.0631 |
| `3840x2160_proc500k_softhdr_angular` | 1.1318 / 1.1328 / 1.1293 | 1.1313 | 0.160 | 0.5300 | 0.1114 | 0.0617 |
| `3840x2160_bundled400k_classic_legacy` | 0.6790 / 0.6789 / 0.6766 | 0.6782 | 0.205 | 0.4212 | 0.2437 | n/a (Classic) |
| `3840x2160_bundled400k_classic_angular` | 0.6764 / 0.6750 / 0.6749 | 0.6754 | 0.121 | 0.4212 | 0.2409 | n/a (Classic) |
| `3840x2160_bundled400k_softhdr_legacy` | 1.0325 / 1.0341 / 1.0355 | 1.0340 | 0.148 | 0.4212 | 0.1119 | 0.0628 |
| `3840x2160_bundled400k_softhdr_angular` | 1.0333 / 1.0294 / 1.0335 | 1.0320 | 0.223 | 0.4212 | 0.1119 | 0.0633 |

Across-scenario noise distribution summary (`noise_summary.json` values; spreadRel = `(max-min)/mean` of the 3 run means; SoftHdr-only pass metrics cover the `18` SoftHdr scenarios, shared metrics cover all `36`):

| Metric key | Scenarios | relSD % min/median/max | spreadRel % min/median/max | Scenario with max relSD |
|---|---:|---|---|---|
| `cpuSubmitMs.mean` | 36 | 0.4858 / 4.613 / 17.0896 | 0.9385 / 8.8927 / 31.8517 | `3840x2160_bundled400k_classic_legacy` |
| `fpsFromMeanFrameIntervalMs` | 36 | 0.0832 / 1.4312 / 20.1164 | 0.1663 / 2.7103 / 37.4659 | `1920x1080_proc50k_classic_legacy` |
| `frameIntervalMs.mean` | 36 | 0.0832 / 1.4275 / 18.2899 | 0.1663 / 2.7318 / 34.7633 | `1920x1080_proc50k_classic_legacy` |
| `gpuTotalMs.mean` | 36 | 0.009 / 0.2029 / 19.2706 | 0.0176 / 0.3853 / 34.5122 | `1920x1080_proc50k_classic_legacy` |
| `pass:BloomPrefilter.mean` | 18 | 0.762 / 2.8418 / 10.8821 | 1.4038 / 5.3099 / 21.6139 | `1920x1080_proc500k_softhdr_legacy` |
| `pass:Composite.mean` | 36 | 0.005 / 1.1007 / 19.8226 | 0.009 / 2.0271 / 35.409 | `1920x1080_proc50k_classic_legacy` |
| `pass:HorizontalBlur.mean` | 18 | 0.0088 / 0.4817 / 3.7844 | 0.0158 / 0.946 / 6.8349 | `1920x1080_proc50k_softhdr_legacy` |
| `pass:StarSplat.mean` | 36 | 0.0006 / 0.0177 / 20.8853 | 0.0013 / 0.0354 / 37.5129 | `1920x1080_proc50k_classic_legacy` |
| `pass:Upscale.mean` | 18 | 0.0174 / 1.0323 / 6.1548 | 0.0314 / 1.9783 / 10.7451 | `1920x1080_proc500k_softhdr_angular` |
| `pass:VerticalBlur.mean` | 18 | 0.014 / 0.9089 / 2.8494 | 0.0257 / 1.5888 / 4.9399 | `1920x1080_proc500k_softhdr_angular` |

#### Reference Pixel Capture, Cross-Repeat Identity, and Cross-Driver Metrics

- Cross-repeat raw `.rgba` SHA-256 comparison before packing: repeat 2 vs repeat 1 `36/36` equal (`True`), repeat 3 vs repeat 1 `36/36` equal (`True`). Full 36 scenario raw RGBA SHA-256 map retained in `e0_verification_summary.json` (`hwRawRgbaSha256ByScenario`) and in `hardware/pixels/pixel_manifest.json`.
- `benchmark_pixels.py compare` on repeat 2 bundle vs repeat 1 bundle: `{'scenariosCompared': 36, 'bitIdenticalCount': 36, 'allBitIdentical': True, 'worstMaxAbsDiffByte': 0, 'worstMeanAbsDiffByte': 0.0, 'worstRmsByte': 0.0}` (tool wall `62.43s`); repeat 3 vs repeat 1: `{'scenariosCompared': 36, 'bitIdenticalCount': 36, 'allBitIdentical': True, 'worstMaxAbsDiffByte': 0, 'worstMeanAbsDiffByte': 0.0, 'worstRmsByte': 0.0}` (tool wall `62.09s`). Pack tool wall per 36-scenario bundle: `~24.6–25.5s` (exact times in earlier tool runs: `25.49`, `25.12`, `24.99`, `24.62s`). Note for later scopes: `compare` on 36 mixed-resolution bundles takes ~`62s` so invoke with subprocess timeout `>= 120s`.
- Hardware vs WARP cross-driver pixel comparison (`hw_vs_warp_pixel_comparison.json` retained with all 36 per-scenario metric rows): `{'scenariosCompared': 36, 'bitIdenticalCount': 0, 'allBitIdentical': False, 'worstMaxAbsDiffByte': 3, 'worstMeanAbsDiffByte': 0.00034481095679012345, 'worstRmsByte': 0.018861124747717756}`. Cross-driver outputs are NOT bit-identical (`0/36` bit-identical; max byte diff `3/255`), recorded as measured without interpretation — E1–E7 experiments should compare same-driver baseline vs candidate pixels on WARP and hardware respectively.
- Packed hardware reference bundle `build/optimization-ab/baseline/hardware/pixels/`: `73` files (`36` `.png`, `36` `.rgba.zlib`, `1` `pixel_manifest.json`), total `16,187,439` bytes. WARP bundle `build/optimization-ab/baseline/warp/pixels/`: `73` files, total `16,187,901` bytes.
- Visual inspection via `ReadMediaFile`: inspected `hardware/pixels/2560x1440_proc50k_softhdr_legacy.png` (`2560x1440` original, 78,881 B; clean point-star field on black background, no UI or corrupt regions) and `warp/pixels/2560x1440_bundled400k_softhdr_angular.png` (`2560x1440` original, 120,004 B; dense star field rendered cleanly). Also every PNG in all packed bundles is losslessly verified by decoding filter-0 IDAT in tests (`decode_png_filter0`) — and `pack` itself verified all `.rgba.zlib` on-disk decompressions match raw bytes.

#### Fix Validation Sub-Phase 3, 4, 5 — Adjacent Code and Preservation Checks

- Release `cmake --install` from isolated build tree into temporary prefix (later deleted in cleanup): `rc=0`.
- Installed `bin/TheStarsBenchmark.exe --version`: `TheStarsBenchmark 0.1.0
` (`rc=0`). Installed hardware `--smoke`: `{'mode': 'smoke', 'refGrade': False, 'n': 16, 'complete': True}` (`rc=0`, 16 scenarios, `referenceGrade=false`). Installed `--custom` 2560x1440 `bundled400k` with capture: `{"catalogSourcePath": "C:\\Users\\Matt\\source\\repos\\TheStars\\build\\optimization-ab\\work\\install_prefix\\assets\\catalogs\\hyg_v42_tycho2_400k.bin", "complete": true, "h": 1440, "mode": "custom", "rawCapFiles": ["2560x1440_bundled400k_softhdr_legacy.rgba", "capture_index.json"], "refGrade": false, "scenarioId": "2560x1440_bundled400k_softhdr_legacy", "usesInstallPrefix400k": true, "w": 2560}` — resolved bundled `400k` from install prefix `<exeDir>/../assets/` candidate 1 (`usesInstallPrefix400k=True`).
- External `find_package` consumer (verbatim `docs/INTEGRATION.md` §2 `CMakeLists.txt`/`main.cpp`) against temporary install prefix: cfg/build/run `rc=[0, 0, 0]`, stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, clean CWD left with `0` files.
- `TheStarsMinimalD3D11` Release clean-CWD run on install-prefix `RealSky.bin` into temp BMP: `stateRestored=1`, BMP size `8,294,454` bytes, `rc=0`.
- Retained full 32-scenario report and all retained C28/C34/C37/C38/C39 artifacts: all protected manifest `build/` files (incl. `build/benchmarks` 8 files, `build/c28-real-export` 7 files, `build/native-audit`, `build/renderer-validation`, `build/generator-validation`, and C41 `build/release` — checked separately by untouched paths) preserved. `ExportTests` during full CTest updated 7 `build/c28-real-export` mtimes; content sha256 had `0` changes and original `mtime_ns` was restored via `os.utime`, after which all 27 protected manifest files matched baseline sha256/size/`mtime_ns` with `0` mismatches. Post-cleanup spot/full check over all `build/` entries in manifest again gave `0` mismatches.
- 'Do Not Fix What Is Not Broken' check (related systems and exact verification):
  - Standard `--full` and `--smoke` CLI behavior/matrices/defaults/`referenceGrade`/overwrite refusal: pre/post reproduction table above (identical modes, referenceGrade, scenario IDs/counts, settings/camera/recipes, measurement definitions, schema keys); original `tests/BenchmarkCliSmoke.py` assertions unmodified and passing (`usageCases=23`, overwrite refusal hashes unchanged, WARP smoke 16, failure paths).
  - Renderer/HLSL/state restoration/device removal/zero steady-state allocation/native lifetime: zero edits to `src/` or `include/` or `shaders/` (verified `git diff --name-only`); full CTest `D3D11StateTests`, `D3D11NativeSafetyTests`, `D3D11ResourceTests`, `D3D11RendererTests`, `D3D11GpuTimerTests`, `D3D11CubemapTests`, `ExportTests`, `SessionTests`, `CatalogUseCaseTests` all PASS in Debug and Release CTest `38/38`.
  - C41 packaging/docs links/CMake targets/licenses: `python -B tests/Python.Tests/test_doc_audit.py` `9/9 OK`; install prefix external consumer and installed binary runs above pass.
  - Catalog/schema/session data: bundled `.bin` files and `assets/` untouched; catalog load/generation via unchanged `StrcCatalogRepository`/`ProceduralCatalogGenerator` paths.

#### Retained Paths and Cleanup Record

| Retained location under `build/optimization-ab/` | File count | Total bytes |
|---|---:|---:|
| `baseline (root files)` | 3 | 243,227 |
| `baseline/hardware/pixels` | 73 | 16,187,439 |
| `baseline/hardware/repeat_1` | 4 | 590,019 |
| `baseline/hardware/repeat_2` | 4 | 590,278 |
| `baseline/hardware/repeat_3` | 4 | 589,969 |
| `baseline/reproduction/post_change/full_hw` | 4 | 527,348 |
| `baseline/reproduction/post_change/smoke_hw` | 4 | 97,880 |
| `baseline/reproduction/post_change/smoke_warp` | 4 | 87,559 |
| `baseline/reproduction/pre_change/full_hw` | 4 | 526,817 |
| `baseline/reproduction/pre_change/smoke_hw` | 4 | 97,802 |
| `baseline/reproduction/pre_change/smoke_warp` | 4 | 87,402 |
| `baseline/warp/pixels` | 73 | 16,187,901 |
| `baseline/warp/timing` | 4 | 179,127 |

Total retained `build/optimization-ab/baseline/` size = `35,992,768` bytes (`35.993` MB).
- Retained directory layout:
  - `build/optimization-ab/baseline/hardware/repeat_{1,2,3}/` — each holds standard 4 report files (`benchmark_report.json`, `benchmark_summary.csv`, `benchmark_report.md`, `environment.json`) from one 36-scenario AMD hardware run (20 warmup / 120 frames; `mode=custom`, `referenceGrade=false`).
  - `build/optimization-ab/baseline/hardware/pixels/` — `36` lossless `.rgba.zlib`, `36` `.png`, `pixel_manifest.json` (repeat 1 pixels; bit-identical to repeats 2 & 3).
  - `build/optimization-ab/baseline/warp/timing/` — 4 report files from WARP custom run (`warmup=2`, `frames=4`, `36` scenarios; non-reference timing).
  - `build/optimization-ab/baseline/warp/pixels/` — `36` lossless `.rgba.zlib`, `36` `.png`, `pixel_manifest.json` (WARP pixel reference).
  - `build/optimization-ab/baseline/noise_summary.json` — 36-scenario across-repeat noise distributions (`ddof=1` sample stddev etc., formulas embedded).
  - `build/optimization-ab/baseline/hw_vs_warp_pixel_comparison.json` — full 36-row cross-driver baseline pixel diff metrics.
  - `build/optimization-ab/baseline/e0_verification_summary.json` — consolidated raw build/CTest/reproduction/run/preservation summary and per-scenario raw RGBA SHA-256 map.
  - `build/optimization-ab/baseline/reproduction/{pre_change,post_change}/{full_hw,smoke_hw,smoke_warp}/` — 24 report files documenting standard-mode reproduction before and after edits.
- Intentionally retained work item per accepted `E0-D7`: `build/optimization-ab/work/build/` — isolated offline CMake build tree for E1–E7 incremental builds. Only `build` remains inside `build/optimization-ab/work/` (`workChildrenRemaining = ['build']`).
- Deleted in cleanup: raw `.rgba` scratch files (all removed by `pack` after verified round-trip, and temp packed repeat 2/3 bundles deleted), all temp install prefix, external consumer build/source/CWD dirs, MinimalD3D11 BMP and temp CWDs, isolated run APPDATA/CWD directories, WARP/AMD capture raw staging dirs, CTest `.log`/`.junit.xml` files and intermediate JSON step files after transcription, `build/e0_baseline_manifest_tmp.json` (deleted after final checks passed), all `__pycache__` under `tools/` and `tests/` (`remainingPycacheCount = 0`). Other `build/` top-level directories (`benchmarks`, `c28-real-export`, `generator-validation`, `native-audit`, `release`, `renderer-validation`, `windows-msvc`) are pre-existing directories left in place.

#### Final Preservation, Frozen Gate, and Git Audit

- Final `protectedMismatchCountAfterCleanup = 0` across all manifest `build/` files (sha256/size/`mtime_ns` match pre-E0 baseline). Real user APPDATA `session.json` and `settings.json` exact sha256/size/`mtime_ns` match E0-start baseline (`appDataExactAfterCleanup = true`): `session.json` sha `43a08b7af9677957cbbfc0cf147bc16e8270297b70ab4840e3c3277f828fe66e` `mtime_ns=1798273298328593300`, `settings.json` sha `bbd0e9602e736af4b8d0f4e5ec406f9dffe132a232a0b6794d8811529292c43a` `mtime_ns=1798273298322563700`. `C:\Users\Matt\Documents\TheStars` `exists=false`.
- `GATES.md` SHA-256 after all work = `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` (identical to Phase 0 baseline; file never edited).
- `git rev-parse HEAD` = `79a006927e3e672f9cfdfe41148d169f76e02c41` (baseline unchanged — zero commits, zero pushes). Other sessions' files untouched (only this session's `PROGRESS_LOG.md` written).

#### E0 Concerns / Observations Carried to Later Experiments (raw facts only, no interpretation)

- `1920x1080_proc50k_classic_legacy` `gpuTotalMs.mean` across the 3 AMD runs had run values `0.120879 / 0.170780 / 0.174507` ms (across-run `relativeSampleStddev = 19.27%`, `spreadRel = 34.51%`), whereas repeats 2 and 3 are close; `pass:StarSplat` and `pass:Composite` max relative stddev outliers also occur on that scenario. Later G2 accept/revert decisions should check per-scenario noise (or run more repeats / compare run subsets) rather than using only median noise thresholds.
- Some `cpuSubmitMs.mean` (max spreadRel `31.85%` on `3840x2160_bundled400k_classic_legacy`) and `frameIntervalMs.mean` (max spreadRel `34.76%` on `1920x1080_proc50k_classic_legacy`) values show larger across-run spread than `gpuTotalMs.mean` medians — consistent with small-millisecond CPU/loop interval timing variability; reported raw in `noise_summary.json`.
- Cross-driver hardware vs WARP pixel comparison had `0/36` bit-identical scenarios (`maxAbsDiffByte=3/255` worst case) — E1–E7 experiments must compare each variant against the SAME driver's baseline (hardware-vs-hardware and WARP-vs-WARP), not hardware against WARP.
- WARP timing report at `build/optimization-ab/baseline/warp/timing/` used short `2` warmup / `4` measured frames (per accepted `E0-D4` ruling) to accompany pixel capture and is non-reference; WARP baseline is for pixel comparisons, while WARP timing distributions were not noise-characterized here.
- E1 and E7 downstream scopes must still address `BenchmarkRunner` `ExpectedPassActive`/`pass_mask_incomplete` SoftHdr all-6-pass assumption (`E0-D6`) before skipping/folding SoftHdr passes; E0 deliberately did not change that logic.
- `tools/benchmark_pixels.py compare` wall time on the full 36-scenario bundle is ~`62s` in pure stdlib Python — later E1–E7 scripts should set subprocess timeout `>= 120s` (pack is ~`25s` per bundle).

### E1 Experiment — Fold Upscale into SoftComposite — Raw Evidence and Verdict (2026-12-26)

- Baseline commit: `700c0bd11447475fdec3ca7ae422194011986ea8` (E0 committed baseline). Scope E1 only. `GATES.md` untouched (`834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`). No commits/pushes. E2 not begun.

#### Production Candidate and Pass-Mask / Factory / Test / Doc Changes

- Fold: `D3D11Renderer::Render` SoftHdr branch no longer runs separate Stage 4 `Upscale` pass into full-resolution `SoftFullBloomTarget` (`R11G11B10_FLOAT`). Removed `Impl::SoftFullBloomTarget` (`Texture`/`Rtv`/`Srv`), `Impl::SoftUpscalePS` pixel-shader object, `softUpscaleCB` constant-buffer upload per SoftHdr render, full-resolution upscale `Draw(3,0)` and `Upscale` Begin/End timer brackets. SoftComposite stage now explicitly sets full `viewport` and binds `softCompositeSrvs[2] = {hdrSrv, softTempSrv}` (`SoftTempTarget` = half-res blurred bloom output from VerticalBlur at `t1`) and renders existing unchanged `SoftComposite.hlsl` (`BloomTexture.SampleLevel(linearSampler, uv, 0.0f)` at `uv = position.xy * InvScreenSize` — same UV and same linear sampler as former `Upscale.hlsl`). Added explicit `RSSetViewports(1, &viewport)` for SoftComposite because half-res blur viewport was previously followed by full-res Upscale viewport. Classic branch untouched. `RenderCubemapFace` save/restore no longer carries removed `SoftFullBloomTarget`.
- Shaders/build: removed `Upscale.hlsl` from `cmake/shaders.cmake` Soft bundle (4 entries now; `ENTRY_POINTS`/`ENTRY_CONSTANTS` 4 entries) and deleted `shaders/Upscale.hlsl`; removed `THESTARS_LAYOUT_SOFT_UPSCALE` branch/comment from `shaders/ShaderLayout.hlsli`; added `BloomTexture` half-res comment. `SoftComposite.hlsl` logic unchanged.
- `D3D11GpuTimer::ActiveMaskForMode`: SoftHdr mask now `StarSplat | BloomPrefilter | HorizontalBlur | VerticalBlur | Composite` (`0x2F`) instead of `0x3F`. Classic unchanged (`0x21`). `BeginPass`/`EndPass` skip non-active bits and `PollPending` skips GetData for inactive timestamps -> publishes `PassGpuTimeValid[4]=false`, `PassGpuTimeMs[4]=0.0` on valid SoftHdr cohorts. Generator Performance tab skips invalid passes so `Upscale` row omitted without UI code edits (`performance.upscale` string ID still referenced -> AC28 inventory unchanged).
- `BenchmarkRunner` (`src/Application/Performance/BenchmarkRunner.cpp`): `ExpectedPassActive` SoftHdr now `p != Upscale` (`expectedActive=false`); runner still requires active passes valid with count==gpu count and inactive passes `0` samples (unexpected Upscale samples fail `pass_mask_incomplete` — unit-tested). `PassSampleDefinition` string updated. `referenceGrade` formula unchanged.
- Tests updated: `D3D11NativeSafetyTests` explicit Create factory calls `== 18U` and Resize underlying factory calls `== 9U` checks, S04 cubemap floor `>=13U -> >=12U` (measured `15 -> 12`), S03 CB Map expected `totalCbCases` `7 -> 6` (`2` Classic + `4` SoftHdr CB Maps). `BenchmarkRunnerTests` fake stats Soft mask excludes Upscale, updated pass checks, added Soft normal Upscale-zero completion and unexpected-Upscale `pass_mask_incomplete` checks (`checks` `92 -> 95`), negative-pass test moved from inactive index 4 to active index 1 (`BloomPrefilter`). `D3D11RendererTests` real Soft benchmark expects 5 valid active passes and Upscale inactive/zero. `D3D11GpuTimerTests` Soft End-only timestamps `14 -> 12` (ring saturation 4-frame `56 -> 48`), 5 active values exact + Upscale invalid/zero (`BloomIntensity==0` still 5 active), invariant mask updated. `tests/BenchmarkCliSmoke.py` Soft pass expectedActive `p != 4` and Soft CSV `pass4_mean_ms` empty check.
- Docs/comments updated: `README.md`, `docs/PERFORMANCE.md`, `docs/GENERATOR.md`, `docs/INTEGRATION.md`, `docs/VALIDATION.md` (image byte/hash unchanged; noted historical pre-fold 6-row screenshot), `include/TheStars/Core/RenderStatistics.h` and `include/TheStars/D3D11/D3D11Renderer.h` comments, `CHANGELOG.md` `Unreleased` entry. `python -B tests/Python.Tests/test_doc_audit.py` -> `Ran 9 tests ... OK` (`rc=0`).

| Changed / deleted / new source file | Size (bytes) | SHA-256 |
|---|---:|---|
| `CHANGELOG.md` | 7,806 | `4053cc1c5e1515335529f53ca5338fa13fb82f0854b629ef7b46d0fec8db3753` |
| `README.md` | 37,352 | `8b93f075cb912b830c4ea4bd7b13447e053d5b9d4abc4c5d1182f1c11d9a8682` |
| `cmake/shaders.cmake` | 11,416 | `03c07a7d0966a8d35f2dfdf698f661f682b1ac1e82dc39e765d2826766378399` |
| `docs/GENERATOR.md` | 114,863 | `a6b419008d1b0c217d3ee5c283269f0a3dcd7922d89fcf5428760125abf8733d` |
| `docs/INTEGRATION.md` | 49,979 | `0ea55e4fd25d2f7fad868c1c18f1de31083a24876c33c9776a37a7809525b058` |
| `docs/PERFORMANCE.md` | 70,731 | `b59196dc67d6a5501f77954c6a211a0178d804a6248dd09f078c12dad0396b4b` |
| `docs/VALIDATION.md` | 81,127 | `083e4fc544062f4b60afffadcbe8ef408074ccf4dd14e88ccb63bc9b9744f36a` |
| `include/TheStars/Core/RenderStatistics.h` | 1,393 | `44ff8fe5d4160449c003928021fc3d9c440292790d7569832dc1fa101a5fcfb0` |
| `include/TheStars/D3D11/D3D11Renderer.h` | 7,296 | `d93c14409ec5f62665b6b5ecf79ea9ea259e30808f2a112c953c25f1d80b4235` |
| `shaders/ShaderLayout.hlsli` | 5,117 | `6103e961a14fceeff3af98e5b77b2af25d32754eae434ba46ec41e18b1a5f9f5` |
| `shaders/Upscale.hlsl` | — | DELETED |
| `src/Application/Performance/BenchmarkRunner.cpp` | 19,421 | `85bca3991ea5e50fb8bfd68314d61c6c1ce2c9a9afd61fa381060db09e58b449` |
| `src/Infrastructure/Rendering/D3D11/D3D11GpuTimer.cpp` | 17,833 | `4aebc4a899e5f2314771056c0293522789702e8989c176f5bb4d47e8b0e98cfa` |
| `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` | 62,379 | `bed7de104fbc3624fbd88b41e1d4ee8f884419ff988804ae6e4b0d0195d38885` |
| `tests/Application.Tests/BenchmarkRunnerTests.cpp` | 41,314 | `116d096b15199e27573e314b16297fdc577cc2996908e8220ff551856e867776` |
| `tests/BenchmarkCliSmoke.py` | 33,870 | `6e2b7b5e529b68dbe7e74710890e7eed7258d8d11b360aafc7715cbe75032395` |
| `tests/Infrastructure.Tests/D3D11GpuTimerTests.cpp` | 89,086 | `a8fcf489a6146bb53d50085af30cbd9d3b349d2415a592bcaf8dc82c5d64bdaa` |
| `tests/Infrastructure.Tests/D3D11NativeSafetyTests.cpp` | 91,272 | `1bfe29a3bf17aa331d501d79e25d3335c1f50e7b920938760bc4f8b8fe32a94f` |
| `tests/Infrastructure.Tests/D3D11RendererTests.cpp` | 120,636 | `bc393faf9091c1fcaa12bc0c95d2d25bcdfdfbf943ed706647054e7b8f66f743` |

#### Resource / Factory / CB Map Changes (Measured)

- Removed full-res `SoftFullBloomTarget` (`R11G11B10_FLOAT` = 4 B/px) GPU texture bytes per renderer size: 1920x1080 = `8,294,400` B (`7.91` MiB); 2560x1440 = `14,745,600` B (`14.06` MiB); 3840x2160 = `33,177,600` B (`31.64` MiB). Removed `1` PS object at `Create`, `3` factory calls per `ResizeTarget`, `1` CB Map upload per SoftHdr render, and `2` timestamp queries per SoftHdr timed frame.

| Native safety metric | Before E1 (E0 binary) | After E1 |
|---|---|---|
| `B03-resizetarget-one-shot-bad-alloc-ordinals` | `allocs=16 tested=16 escapes=0 nonFailure=0 refLeaks=0` | `None` |
| `C01-create-factory-fail-before-create-all-stages` | `factoryStages=19 cases=19 badCases=0` | `None` |
| `C02-create-factory-fail-after-create-all-stages` | `factoryStages=19 cases=19 badCases=0` | `None` |
| `C03-create-factory-simulated-removal-all-stages` | `stagesPerHr=19 totalCases=54 badCases=0` | `None` |
| `S02-resizetarget-factory-faults-WARP` | `underlyingFactoryCalls=12 badCases=0` | `None` |
| `S03-render-cb-map-faults-state-WARP` | `totalCbCases=7 (check `totalCbCases == 7`)` | `None` |
| `S04-cubemap-faults-preserve-stats-viewport-WARP` | `factoryCallsPerCubemap=15 measureOk=1 cases=32 badCases=0 (and HARDWARE row same factoryCallsPerCubemap=15)` | `None` |

- Post direct native runs: `D3D11NativeSafetyTests: checks=168 failures=0 matrixRows=42 matrixRowsFailed=0` (`rc=0`), `BenchmarkRunnerTests: checks=95 failures=0` (`rc=0`), `D3D11GpuTimerTests: checks=275 failures=0` (`rc=0`).

#### Build and Test Results

- Post-final-edit full builds: Release `rc=0` (`7.47s` incremental, `0` `warning C`, `0` errors), Debug `rc=0` (`5.86s` incremental, `0` `warning C`, `0` errors).
- Focused CTest (10 suites: GpuTimer/Renderer/State/NativeSafety/Resource/Cubemap/Wic/BenchmarkRunner/Export/BenchmarkCli): Release `10/10` PASS (`65.21s` total), Debug `10/10` PASS (`126.32s` total).
- Full CTest Debug: `38/38` PASS (`rc=0`, `212.02s`); Full CTest Release: `38/38` PASS (`rc=0`, `101.76s`) — `failedNames=[]` both, JUnit test count `38`.
- Retained-artifact preservation note: full CTest `ExportTests` wrote new SoftHdr PNGs over 6 `build/c28-real-export` files because E1 changes SoftHdr bloom rounding slightly (`ExportTests` itself passed `158` checks). All 6 original baseline PNGs were restored byte-identically by running pre-E1 `build/windows-msvc/tests/Release/ExportTests.exe` (`rc=0`, `failures=0`, deterministic repeat export) and original `mtime_ns` restored via `os.utime`. Immediately before manifest deletion all `225` protected manifest files (incl. E0 `build/optimization-ab/baseline`, `build/benchmarks`, `build/c28-real-export`, `build/native-audit`, `build/release`, bundled `.bin`, `GATES.md`) matched pre-E1 sha256/size/`mtime_ns` with `0` mismatches (`e1_test_and_factory_summary.json` records `manifestMismatchesBeforeManifestDelete = 0`, `appDataExactBeforeManifestDelete = True`). After `work/` cleanup only non-protected scratch was removed.

#### A/B Matrix Execution (Exact Settings, Sample Counts, Commands, Wall Times)

- Same 36-scenario custom matrix as E0: `1920x1080`, `2560x1440`, `3840x2160`; pool order `[proc50k, proc500k, bundled400k]` (50k procedural, 500k procedural, bundled 400k expanded Tycho-2); blooms `Classic`, `SoftHdr`; sizes `Legacy`, `Angular`. Fixed `Camera{}` (`verticalFovDegrees=60`, identity basis) and `RenderSettings{}` defaults (`exposure=3`, `legacyPixelSigma=0.5`, `angularSigma=1.0`, `bloomThreshold=0.08`, `bloomIntensity=0.5`, `Tonemapping=ACES`, `Output=Srgb`). Offscreen `DXGI_FORMAT_R8G8B8A8_UNORM`, `offscreen_flush_event_sync`, `maxFramesInFlight=2`, `vsync=false`.
- AMD variant repeat 1 command (repeats 2 and 3 identical except `hw_repeat_2`/`repeat_2` and `hw_repeat_3`/`repeat_3` path segments; each run used its own fresh isolated APPDATA and external CWD with `THESTARS_*` removed):

```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e1_raw\hw_repeat_1 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e1\variant\hardware\repeat_1
```

WARP variant pixel command:

```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver warp --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 2 --frames 4 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e1_raw\warp --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e1\variant\warp\timing
```


| Variant run | rc | Wall (s) | `complete` / `referenceGrade` | Scenarios | Stdout prefix |
|---|---:|---:|---|---:|---|
| `hw_repeat_1` | 0 | 11.81 | True / False | 36 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 ...` |
| `hw_repeat_2` | 0 | 11.97 | True / False | 36 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 ...` |
| `hw_repeat_3` | 0 | 12.33 | True / False | 36 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 ...` |
| `warp` pixel run | 0 | 78.55 | True / False | 36 | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 ...` |

All runs created `0` files in their isolated `APPDATA` and `0` files in their CWD (`app=0 cwd=0` measured for all 4). Variant cross-process pixel SHA-256 equality: repeat 2 == repeat 1 on `36/36`, repeat 3 == repeat 1 on `36/36`. Pack walls: hardware `27.24s`, WARP `26.92s`; compare walls: AMD vs E0 `69.83s`, WARP vs E0 `64.39s`.

#### Pixel Comparison and Numerical Difference Explanation (Same-Driver Baseline vs Variant)

- AMD: `18/36` bit-identical = `18/18` Classic bit-identical and `0/18` SoftHdr bit-identical. Worst SoftHdr `maxAbsDiffByte = 2` (`/255`), `worstMeanAbsDiffByte = 0.000230356` bytes, `worstRmsByte = 0.015388` byte units. Max changed-pixel fraction across AMD scenarios = `0.000557485` (`0.05575%` of pixels; `>= 99.944%` pixels identical in every scenario).
- WARP: `18/36` bit-identical = `18/18` Classic bit-identical and `0/18` SoftHdr bit-identical. Worst `maxAbsDiffByte = 2`, `worstMeanAbsDiffByte = 0.000237590`, `worstRmsByte = 0.015611`. Max changed-pixel fraction = `0.000570988` (`0.05710%`).
- Exact aggregate nonzero RGB signed-diff channel-sample histogram across all 36 scenarios: AMD `{-1: 14486, -2: 181}` (`0` positive diffs); WARP `{-1: 15086, -2: 188}` (`0` positive diffs).
- Explanation: UV (`position.xy * InvScreenSize` at mip 0) and `linearSampler` are identical between old Upscale pass and new SoftComposite sample. What changed is removing one intermediate write+read of the bilinearly interpolated bloom into a full-resolution `R11G11B10_FLOAT` (5-bit mantissa) render target before composite: new SoftComposite bilinearly interpolates half-res `R11G11B10_FLOAT` bloom texels directly and combines with star HDR before intensity multiply/ACES/sRGB; old path rounded that interpolated value into a second `R11G11B10_FLOAT` storage step at full-res dimensions and sampled it again. Hardware fixed-point bilinear weight quantization also depends on source texture dimensions. The tiny bloom-value rounding shift produces at most `2/255` 8-bit sRGB steps on `<= 0.057%` of bloom-halo pixels (all measured diffs negative `-1`/`-2`; exact split between R11G11B10 write rounding and fixed-point bilinear weight rounding not separately isolated). Variant is deterministic (`36/36` pixels bit-identical across 3 separate AMD processes). Classic code untouched -> `18/18` Classic scenarios `100%` bit-identical on both drivers.
- Visual inspection via `ReadMediaFile` on 1440p SoftHdr: baseline hardware `2560x1440_bundled400k_softhdr_legacy.png` vs variant hardware `2560x1440_bundled400k_softhdr_legacy.png` — visually indistinguishable clean starfields on black, no visible halos/brightness shift/banding; also inspected variant hardware `2560x1440_proc500k_softhdr_angular.png` and variant WARP `2560x1440_bundled400k_softhdr_legacy.png` (`120,008` B, `2560x1440`) — clean crisp point stars, no artifacts. No unexplained image regression.

#### Timing A/B Results (3 AMD Baseline Repeats vs 3 AMD Variant Repeats, 20 Warmup / 120 Measured Frames)

- SoftHdr `gpuTotalMs` mean of run means averaged across 18 SoftHdr scenarios: E0 `0.692067` ms -> E1 `0.632405` ms; mean per-scenario gain `+9.4032%` (range `+4.0590%` to `+15.6641%`). Target 1440p SoftHdr mean gain = `+9.1044%` (range `+5.6916%` to `+14.8658%`). Minimum `gain/SE_diff` over all 18 SoftHdr scenarios = `21.97` (every SoftHdr GPU-total gain is `> 21.9x` the standard error of difference -> well beyond noise).
- Composite pass alone mean: E0 `0.064594` ms -> E1 `0.065248` ms (mean per-scenario Composite gainPct `-1.334%` i.e. composite itself ~`+0.0007 ms` slower on average — expected since it absorbs the bloom sample), while total GPU time drops by approximately the whole removed Upscale pass cost (`Upscale` baseline means ~`0.0254` ms at 1080p, ~`0.044` ms at 1440p, ~`0.097` ms at 4K; measured absolute GPU total savings ~`0.028–0.032` ms at 1080p, `0.047–0.050` ms at 1440p, `0.099–0.103` ms at 4K).
- Upscale pass in variant reports: `passGpu[4]` has `expectedActive=false`, `valid=false`, `sampleCount=0`, `samples.passGpuMs[4]=[]`, CSV `pass4_mean_ms` empty on SoftHdr (verified in CTest and installed benchmark smoke JSON).
- CPU submit (`cpuSubmitMs`) raw means: Classic unchanged control mean base `0.01004` ms vs variant `0.01249` ms; SoftHdr mean base `0.01302` ms vs variant `0.01564` ms. Both Classic (unchanged code) and SoftHdr show the same `~+0.0025 ms` (~`2.5 µs`) session-level CPU-submit offset, so that micro-scale offset is not caused by E1.
- Classic GPU control `gainPct`: 17 of 18 Classic scenarios in `[-1.68%, +0.61%]`; single outlier `1920x1080_proc50k_classic_legacy` (`+19.04%`) is the same baseline-outlier scenario from E0 (`E0` run1 mean `0.1209` ms vs runs 2/3 `0.1708`/`0.1745` ms). All 18 SoftHdr scenarios have positive GPU gain `>= +4.06%` and `gain/SE >= 22`.

| SoftHdr Scenario ID | E0 GPU mean (ms) | E1 GPU mean (ms) | GPU gain (ms) | GPU gain % | gain/SE_diff | E0 Comp (ms) | E1 Comp (ms) | E0 Upscale mean (ms, removed) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_softhdr_legacy` | 0.2238 | 0.1916 | 0.0322 | 14.38 | 30.01 | 0.0303 | 0.0313 | 0.0256 |
| `1920x1080_proc50k_softhdr_angular` | 0.2215 | 0.1901 | 0.0313 | 14.15 | 57.33 | 0.0304 | 0.0309 | 0.0255 |
| `1920x1080_proc500k_softhdr_legacy` | 0.7193 | 0.6878 | 0.0315 | 4.38 | 25.47 | 0.0297 | 0.0308 | 0.0253 |
| `1920x1080_proc500k_softhdr_angular` | 0.7186 | 0.6894 | 0.0292 | 4.06 | 21.97 | 0.0297 | 0.0304 | 0.0254 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.6039 | 0.5746 | 0.0294 | 4.86 | 30.76 | 0.0300 | 0.0307 | 0.0254 |
| `1920x1080_bundled400k_softhdr_angular` | 0.6034 | 0.5763 | 0.0271 | 4.49 | 50.07 | 0.0303 | 0.0303 | 0.0254 |
| `2560x1440_proc50k_softhdr_legacy` | 0.3364 | 0.2876 | 0.0489 | 14.52 | 37.39 | 0.0528 | 0.0535 | 0.0435 |
| `2560x1440_proc50k_softhdr_angular` | 0.3365 | 0.2865 | 0.0500 | 14.87 | 90.76 | 0.0527 | 0.0532 | 0.0461 |
| `2560x1440_proc500k_softhdr_legacy` | 0.8224 | 0.7743 | 0.0481 | 5.85 | 34.38 | 0.0507 | 0.0519 | 0.0434 |
| `2560x1440_proc500k_softhdr_angular` | 0.8223 | 0.7755 | 0.0468 | 5.69 | 43.99 | 0.0508 | 0.0528 | 0.0445 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.7197 | 0.6703 | 0.0494 | 6.86 | 22.63 | 0.0529 | 0.0526 | 0.0452 |
| `2560x1440_bundled400k_softhdr_angular` | 0.7201 | 0.6709 | 0.0492 | 6.83 | 30.58 | 0.0531 | 0.0529 | 0.0448 |
| `3840x2160_proc50k_softhdr_legacy` | 0.6393 | 0.5404 | 0.0989 | 15.47 | 62.85 | 0.1106 | 0.1132 | 0.0971 |
| `3840x2160_proc50k_softhdr_angular` | 0.6405 | 0.5402 | 0.1003 | 15.66 | 72.95 | 0.1121 | 0.1119 | 0.0969 |
| `3840x2160_proc500k_softhdr_legacy` | 1.1320 | 1.0324 | 0.0996 | 8.80 | 39.34 | 0.1114 | 0.1122 | 0.0967 |
| `3840x2160_proc500k_softhdr_angular` | 1.1313 | 1.0287 | 0.1025 | 9.06 | 62.36 | 0.1114 | 0.1111 | 0.0957 |
| `3840x2160_bundled400k_softhdr_legacy` | 1.0340 | 0.9341 | 0.0999 | 9.66 | 92.47 | 0.1119 | 0.1120 | 0.0968 |
| `3840x2160_bundled400k_softhdr_angular` | 1.0320 | 0.9325 | 0.0996 | 9.65 | 72.29 | 0.1119 | 0.1130 | 0.0966 |

#### Adjacent Checks, Cleanup, Preservation, and Verdict

- Temp Release install (`rc=0`, temp prefix deleted): external `find_package` consumer cfg/build/run `rc=[0, 0, 0]`, exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, CWD files `[]`. Installed `TheStarsGenerator --version` -> `rc=0`, `'TheStars Generator 0.1.0\n'`; installed generator `--smoke` (isolated smoke APPDATA and output paths) -> `rc=0`, exact `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'`, smoke `activeCatalogPath` == install prefix `RealSky.bin` (`True`). Installed `TheStarsBenchmark --smoke` -> `16/16` `complete=True referenceGrade=False` and Soft `passGpu[4]` = `{'expectedActive': False, 'valid': False, 'sampleCount': 0}`.
- Cleanup: `work/` now contains ONLY `build` (isolated build tree retained for E2+); all temporary CTest logs/JUnit/build logs (key results saved in `e1_test_and_factory_summary.json`), temp install prefix, consumer dirs, smoke dirs, isolated APPDATA/CWD dirs, raw capture staging dirs, and `build/e1_baseline_manifest_tmp.json` deleted. `__pycache__` under `tools/`/`tests/` = `0`. `build/e1_finalize_tmp.py` deleted.
- Post-cleanup real APPDATA exact (`True`): `session.json` sha `43a08b7af9677957cbbfc0cf147bc16e8270297b70ab4840e3c3277f828fe66e` and `settings.json` sha `bbd0e9602e736af4b8d0f4e5ec406f9dffe132a232a0b6794d8811529292c43a` with exact sizes/mtimes. `GATES.md` sha256 `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` unchanged. `HEAD` = `700c0bd11447475fdec3ca7ae422194011986ea8` (no commits, no pushes). E0 `build/optimization-ab/baseline/` retained byte/mtime untouched (`0` manifest mismatches).

Retained intentional E1 audit files under `build/optimization-ab/experiments/e1/`:
- `experiments/e1/adjacent_checks.json` — `899` bytes
- `experiments/e1/e1_ab_analysis.json` — `186,274` bytes
- `experiments/e1/e1_test_and_factory_summary.json` — `1,760` bytes
- `experiments/e1/variant/` — `165` files, `34,488,292` bytes

And inside `variant/`:
- `variant/hardware/` — `85` files, `17,904,835` bytes
- `variant/noise_summary.json` — `158,999` bytes
- `variant/pixel_comparison_amd_vs_e0.json` — `28,681` bytes
- `variant/pixel_comparison_warp_vs_e0.json` — `28,684` bytes
- `variant/warp/` — `77` files, `16,367,093` bytes

**Explicit E1 Verdict: ACCEPT** (retained uncommitted in working tree). Raw grounds: (1) GPU total improves beyond noise on `18/18` SoftHdr scenarios (`+4.06%` to `+15.66%`, mean `+9.40%`, 1440p mean `+9.10%`, minimum `gain/SE_diff = 21.97`); (2) image difference bounded at `2/255` max byte with tiny mean/RMS, Classic `18/18` bit-identical on AMD and WARP, explained by intermediate `R11G11B10_FLOAT` removal, variant bit-deterministic across 3 processes, and visually clean in inspected 1440p images; (3) focused and full Debug/Release CTests pass (`38/38` each), state restoration/zero allocation/native rollback pass with updated factory counts, and installed consumer and generator smoke checks pass.

### E2 Experiment — Paired Bilinear Blur Sampling — Raw Evidence and Verdict (2026-12-26)

- Baseline commit: `711f794cd4125ed0f62ec02428e72bd69c6680bd` (accepted E1, which is the E2 baseline — NOT E0). Scope E2 only. `GATES.md` untouched (`834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`). No commits/pushes. E3 not begun. Pass structure, pass masks, resolutions, thresholds, and other rendering behavior unchanged (only `shaders/BlurX.hlsl` and `shaders/BlurY.hlsl` pixel sampling changed, plus docs/changelog).

#### Shader Candidate Formula and Fetch Count

- Both `BlurX.hlsl` and `BlurY.hlsl` keep the exact same 16-element `kWeights` and `kOffsets` compile-time arrays, `linearSampler` at `SampleLevel(..., 0.0f)`, center tap `color = InputTexture.SampleLevel(linearSampler, uv, 0.0f) * kWeights[0]`, `BloomSpread` multiplier and symmetric `uv + offset` / `uv - offset` evaluation.
- Paired loop `for (int p = 0; p < 7; ++p)` with `iA = 2*p + 1` and `iB = iA + 1` covers tap pairs `(1,2), (3,4), (5,6), (7,8), (9,10), (11,12), (13,14)`:
  - `wA = kWeights[iA]`, `wB = kWeights[iB]`, `combinedWeight = wA + wB`.
  - `combinedOffset = (kOffsets[iA] * wA + kOffsets[iB] * wB) / combinedWeight` (in texel units).
  - BlurX `offset = float2(combinedOffset * TexelSize.x * BloomSpread, 0.0f)`; BlurY `offset = float2(0.0f, combinedOffset * TexelSize.y * BloomSpread)`. Two `SampleLevel(linearSampler, uv ± offset, 0.0f) * combinedWeight` fetches per pair.
- Tap `15` left unpaired: `offset15` with original `kOffsets[15] * TexelSize * BloomSpread`, sampled at both `uv + offset15` and `uv - offset15` each weighted by `kWeights[15]`.
- Fetch count per pixel: `1` center + `7 pairs * 2` (`14`) + `2` (tap 15 both sides) = **`17` fetches/pixel** (vs `1 + 15*2 = 31` before) — fetch reduction `14/31 = 45.16%` of fetches. Weight sum and first moment of offsets algebraically preserved (`sum weights` identical, `combinedOffset * combinedWeight = offsetA*wA + offsetB*wB`); `isfinite` guard and `alpha=1.0` return unchanged.

| Modified file (source/docs; `PROGRESS_LOG.md` updated separately) | Size (bytes) | SHA-256 |
|---|---:|---|
| `CHANGELOG.md` | 8,127 | `44929c95d4bba68db5d757bd8ffd50a812eaf14e0e6aa289d8b06b123032d78a` |
| `docs/PERFORMANCE.md` | 70,997 | `59cba8da17e4cfe5506878f6af5f178661b8d93dfcd93fde977ee7b1401bae2d` |
| `shaders/BlurX.hlsl` | 1,801 | `a3af93e183532d5ee16311fbb237af15b1bf4ed78031f23409e634638f13b90d` |
| `shaders/BlurY.hlsl` | 1,801 | `f18f06b7dece0c871220617f6f0d8f7168785cf863a77ac2c0be7f0cba1b1b4d` |

#### Build and Test Results (No Golden Expectations Needed Changing)

- `BlurX`/`BlurY` compiled by `fxc` with `/nologo /WX /O3` during CMake build: full Release build `rc=0` (`4.75s`, `0` `warning C`, `0` errors), full Debug build `rc=0` (`2.82s`, `0` `warning C`, `0` errors).
- Focused CTest (10 suites: `D3D11GpuTimerTests`, `D3D11RendererTests`, `D3D11StateTests`, `D3D11NativeSafetyTests`, `D3D11ResourceTests`, `D3D11CubemapTests`, `WicEncoderTests`, `BenchmarkRunnerTests`, `ExportTests`, `CLI.TheStarsBenchmark`): Release `10/10` PASS (CTest `Total Test time (real)` = `48.65s`), Debug `10/10` PASS (`111.50s`).
- Full CTest Debug: `38/38` PASS (`rc=0`, wall `205.51s`); Full CTest Release: `38/38` PASS (`rc=0`, wall `90.63s`); `failedNames=[]` both. Existing golden/determinism/seam/energy tests all passed unchanged — no golden values modified.
- Direct Release native checks: `BenchmarkRunnerTests: checks=95 failures=0`, `D3D11NativeSafetyTests: checks=168 failures=0 matrixRows=42 matrixRowsFailed=0` (factory counts unchanged from E1: Create `18`, Resize `9`), `D3D11GpuTimerTests: checks=275 failures=0`, `D3D11RendererTests: checks=353 failures=0`. Python `test_doc_audit.py` `9/9 OK` (`rc=0`).
- Prior-artifact restoration note: full CTest `ExportTests` wrote E2-rendered SoftHdr PNGs over 6 `build/c28-real-export` PNGs (`ExportTests` passed `158` checks). Restored byte-identically with baseline binary `build/windows-msvc/tests/Release/ExportTests.exe` (`rc=0`) and original `mtime_ns` via `os.utime`; verified all `392` protected manifest files (E0 `baseline/`, E1 `experiments/e1/` 168 files, `build/benchmarks`, `build/c28-real-export`, `build/native-audit`, `build/release`, etc.) matched baseline sha256/size/`mtime_ns` with `0` mismatches AFTER `work/` cleanup and before deleting manifest (re-checked after manifest deletion with `0` mismatches too).

#### A/B Commands, Run Walls, and Sample Counts (E2 Variant vs Retained E1 Baseline)

- Retained E1 baseline reports verified settings: `mode=custom`, `complete=True`, `referenceGrade=False`, `36` scenarios, `warmup=20`, `measuredFrames=120`, `targetGpuSamples=120` in all 3 E1 AMD repeat reports (`build/optimization-ab/experiments/e1/variant/hardware/repeat_{1,2,3}/`). E1 baseline pixel bundles at `experiments/e1/variant/{hardware,warp}/pixels/` used for same-driver pixel comparisons.

`hw_e2_1` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e2_raw\hw_repeat_1 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\hardware\repeat_1
```

`hw_e2_2` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e2_raw\hw_repeat_2 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\hardware\repeat_2
```

`hw_e2_3` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e2_raw\hw_repeat_3 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\hardware\repeat_3
```

`warp_e2` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver warp --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 2 --frames 4 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e2_raw\warp --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\warp\timing
```

| E2 run | rc | Wall (s) | warmup / frames | `complete` / `referenceGrade` | Stdout verbatim | APPDATA / CWD files |
|---|---:|---:|---|---|---|---|
| `hw_e2_1` | 0 | 10.89 | 20/120 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\hardware\repeat_1` | 0 / 0 |
| `hw_e2_2` | 0 | 11.11 | 20/120 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\hardware\repeat_2` | 0 / 0 |
| `hw_e2_3` | 0 | 10.99 | 20/120 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\hardware\repeat_3` | 0 / 0 |
| `warp_e2` | 0 | 63.55 | 2/4 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e2\variant\warp\timing` | 0 / 0 |

Cross-repeat E2 pixel SHA-256 identity: repeat 2 == repeat 1 on `36/36`, repeat 3 == repeat 1 on `36/36` (deterministic). Tool command records and exact walls saved in `build/optimization-ab/experiments/e2/e2_runs_and_tests.json` (`pack` walls `26.17s` hardware and `25.90s` WARP; `compare` AMD vs E1 wall `65.48s`, WARP vs E1 wall `64.01s`; all raw `.rgba` deleted by `pack` after verified zlib round-trip).

#### Pixel Comparison Results vs E1 Same-Driver Baseline

- AMD: `18/36` bit-identical = `18/18` Classic bit-identical (`Classic` never runs blur passes -> bit-exact) and `0/18` SoftHdr bit-identical. Worst `maxAbsDiffByte = 2` (`2/255`), `worstMeanAbsDiffByte = 0.000058192` bytes, `worstRmsByte = 0.007628` byte units. Max changed-pixel fraction across all 36 = `0.000161073` (`0.01611%` of pixels — `> 99.983%` pixels identical in every scenario). Signed RGB channel-sample diff histogram: `{'1': 1845, '-1': 1253, '2': 2, '-2': 2}` (e.g. `+1` vs `-1` counts `1845` vs `1253`, only `4` channel samples total at magnitude `2`).
- WARP: `18/36` bit-identical = `18/18` Classic bit-identical. Worst `maxAbsDiffByte = 2`, `worstMeanAbsDiffByte = 0.000053048`, `worstRmsByte = 0.007283`. Max changed-pixel fraction = `0.000148534` (`0.01485%`). Signed histogram: `{'1': 1809, '-1': 1130, '-2': 2, '2': 2}` (`+2` and `-2` counts `2` each).
- Difference explanation (filtering / numerical rounding): paired bilinear sampling algebraically preserves total tap weight (`wA+wB`) and first moment of tap offsets (`(oA*wA+oB*wB)/(wA+wB)`), so DC gain and center of mass are preserved, but replaces two discrete point taps with one bilinear (linear/tent) filter footprint at the weighted mean position — per-pair second moment variance changes slightly by the small between-tap variance `wA*(oA-o)^2/(wA+wB) + wB*(oB-o)^2/(wA+wB)` in texel units, and hardware bilinear fixed-point fractional weights round non-integer combined offsets to subtexel weight increments before intermediate `R11G11B10_FLOAT` storage rounding. Combined with symmetric `±` sampling this shifts a tiny fraction of halo pixels by `±1` LSB (and only `4` channel samples at `±2` per driver) in a near-balanced direction rather than changing overall brightness. Unpaired tap `15` and center tap remain at exact original positions.
- 1440p SoftHdr changed-pixel brightness check (baseline max RGB `<32` vs `>=32` on 8-bit output): `{"2560x1440_proc50k_softhdr_legacy": {"changedMaxRgbLt32": 70, "changedMaxRgbGe32": 91, "nonBackgroundPixelsBaseline": 20829}, "2560x1440_proc50k_softhdr_angular": {"changedMaxRgbLt32": 70, "changedMaxRgbGe32": 91, "nonBackgroundPixelsBaseline": 20829}, "2560x1440_proc500k_softhdr_legacy": {"changedMaxRgbLt32": 152, "changedMaxRgbGe32": 114, "nonBackgroundPixelsBaseline": 189313}, "2560x1440_proc500k_softhdr_angular": {"changedMaxRgbLt32": 152, "changedMaxRgbGe32": 114, "nonBackgroundPixelsBaseline": 189313}, "2560x1440_bundled400k_softhdr_legacy": {"changedMaxRgbLt32": 6, "changedMaxRgbGe32": 1, "nonBackgroundPixelsBaseline": 43352}, "2560x1440_bundled400k_softhdr_angular": {"changedMaxRgbLt32": 6, "changedMaxRgbGe32": 1, "nonBackgroundPixelsBaseline": 43352}}` — changed pixel counts are tiny (`7` pixels on `400k` 1440p out of `3,686,400` pixels; `161`–`266` pixels on `50k`/`500k` 1440p scenarios).
- Visual inspection via `ReadMediaFile` of 1440p SoftHdr images (bloom around bright and faint stars): compared E1 baseline `experiments/e1/variant/hardware/pixels/2560x1440_bundled400k_softhdr_legacy.png` vs E2 `experiments/e2/variant/hardware/pixels/2560x1440_bundled400k_softhdr_legacy.png` — star cores and soft bloom halos around bright stars and faint star profiles visually indistinguishable, no halo widening/shrinking, ring/step artifacts, or dimming; also inspected E2 WARP `experiments/e2/variant/warp/pixels/2560x1440_proc50k_softhdr_angular.png` (`2560x1440`, `78,886` B) — clean point stars and smooth bloom. No meaningful visual degradation.

#### Timing A/B Results vs E1 Baseline (3 AMD Repeats Each, 20 Warmup / 120 Measured Frames)

- Pass changes (18 SoftHdr scenarios; HBlur = `HorizontalBlur` pass, VBlur = `VerticalBlur` pass): HBlur gainPct mean/min/max = `[43.4487, 39.4994, 47.3059]`; VBlur gainPct mean/min/max = `[43.4012, 41.0209, 44.8241]`; 1440p HBlur gainPct mean/min/max = `[43.5981, 43.2926, 43.9647]`. E1 baseline median pass `relativeSampleStddev` for HBlur / VBlur = `0.470%` / `0.787%` vs E2 variant median pass relSD `0.411%` / `1.685%`. `gain/SE_diff` range HBlur `42.75`–`2638.02`, VBlur `27.73`–`5719.92` (minimum `gain/SE_diff` > `27x` on VBlur and `> 42x` on HBlur). Blur speedup `~43%` aligns with fetch reduction `31 -> 17` (`-45.16%` fetches).
- Total SoftHdr GPU `gpuTotalMs` gainPct mean/min/max = `[12.9989, 4.8817, 25.0877]` (mean `+12.9989%`); 1440p SoftHdr total GPU gainPct mean/min/max = `[12.7526, 7.7994, 21.0566]`; total GPU `gain/SE_diff` min = `17.46`. `StarSplat` unchanged control pass gainPct mean/min/max = `[-0.0192, -2.258, 1.1247]` (mean ~0%, confirming measurement baseline stability).
- Classic GPU `gainPct` values (`Classic` never executes blur passes): 17/18 within `-0.51%` to `+0.97%`; one scenario `1920x1080_proc50k_classic_legacy` at `-11.65%` is the recurring baseline-repeat outlier scenario seen in E0/E1 noise records. Full Classic run values in `e2_ab_analysis.json`.

| SoftHdr Scenario ID | E1 GPU mean (ms) | E2 GPU mean (ms) | GPU gain % | GPU gain/SE | E1 HBlur ms | E2 HBlur ms | HBlur gain % | E1 VBlur ms | E2 VBlur ms | VBlur gain % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_softhdr_legacy` | 0.1916 | 0.1652 | 13.79 | 17.5 | 0.0397 | 0.0240 | 39.50 | 0.0391 | 0.0231 | 41.02 |
| `1920x1080_proc50k_softhdr_angular` | 0.1901 | 0.1620 | 14.81 | 63.6 | 0.0393 | 0.0228 | 41.94 | 0.0391 | 0.0226 | 42.28 |
| `1920x1080_proc500k_softhdr_legacy` | 0.6878 | 0.6542 | 4.88 | 74.9 | 0.0392 | 0.0229 | 41.41 | 0.0389 | 0.0223 | 42.72 |
| `1920x1080_proc500k_softhdr_angular` | 0.6894 | 0.6545 | 5.07 | 60.4 | 0.0391 | 0.0226 | 42.22 | 0.0393 | 0.0227 | 42.19 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.5746 | 0.5429 | 5.51 | 40.1 | 0.0392 | 0.0227 | 42.19 | 0.0395 | 0.0224 | 43.19 |
| `1920x1080_bundled400k_softhdr_angular` | 0.5763 | 0.5414 | 6.06 | 57.9 | 0.0392 | 0.0227 | 42.19 | 0.0391 | 0.0228 | 41.74 |
| `2560x1440_proc50k_softhdr_legacy` | 0.2876 | 0.2270 | 21.06 | 53.4 | 0.0676 | 0.0384 | 43.29 | 0.0689 | 0.0384 | 44.18 |
| `2560x1440_proc50k_softhdr_angular` | 0.2865 | 0.2263 | 21.01 | 78.6 | 0.0677 | 0.0384 | 43.29 | 0.0680 | 0.0384 | 43.47 |
| `2560x1440_proc500k_softhdr_legacy` | 0.7743 | 0.7139 | 7.80 | 41.9 | 0.0680 | 0.0381 | 43.96 | 0.0683 | 0.0382 | 44.11 |
| `2560x1440_proc500k_softhdr_angular` | 0.7755 | 0.7130 | 8.06 | 74.5 | 0.0684 | 0.0384 | 43.83 | 0.0673 | 0.0381 | 43.39 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.6703 | 0.6078 | 9.33 | 51.6 | 0.0681 | 0.0382 | 43.86 | 0.0678 | 0.0396 | 41.56 |
| `2560x1440_bundled400k_softhdr_angular` | 0.6709 | 0.6088 | 9.26 | 42.4 | 0.0681 | 0.0386 | 43.35 | 0.0679 | 0.0379 | 44.22 |
| `3840x2160_proc50k_softhdr_legacy` | 0.5404 | 0.4065 | 24.78 | 80.5 | 0.1498 | 0.0843 | 43.75 | 0.1502 | 0.0835 | 44.39 |
| `3840x2160_proc50k_softhdr_angular` | 0.5402 | 0.4047 | 25.09 | 104.2 | 0.1499 | 0.0834 | 44.35 | 0.1511 | 0.0836 | 44.69 |
| `3840x2160_proc500k_softhdr_legacy` | 1.0324 | 0.8929 | 13.52 | 55.6 | 0.1503 | 0.0835 | 44.40 | 0.1505 | 0.0832 | 44.70 |
| `3840x2160_proc500k_softhdr_angular` | 1.0287 | 0.8919 | 13.30 | 104.2 | 0.1493 | 0.0836 | 43.97 | 0.1504 | 0.0836 | 44.42 |
| `3840x2160_bundled400k_softhdr_legacy` | 0.9341 | 0.7899 | 15.43 | 227.5 | 0.1580 | 0.0833 | 47.26 | 0.1506 | 0.0831 | 44.82 |
| `3840x2160_bundled400k_softhdr_angular` | 0.9325 | 0.7904 | 15.24 | 129.9 | 0.1575 | 0.0830 | 47.31 | 0.1496 | 0.0835 | 44.15 |

#### Adjacent Checks, Preservation, Cleanup, Retained Paths, and Verdict

- Temp Release install (`rc=0`, temp prefix later deleted): external `find_package` consumer cfg/build/run `rc=[0, 0, 0]`, exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, CWD files `[]`. Installed `TheStarsGenerator --version` `'TheStars Generator 0.1.0\n'` (`rc=0`); installed generator `--smoke` (`isolated smoke APPDATA/output paths`) `rc=0` exact `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'`, smoke session on install-prefix `RealSky.bin` (`True`). Installed benchmark `--smoke` `16/16` `complete=True referenceGrade=False` with HBlur active/valid (`True`).
- Cleanup: `work/` contains ONLY isolated build tree `build` (retained for E3+); all temp logs/JUnit XMLs after transcription, raw capture dirs, install prefix, consumer dirs, smoke dirs, isolated APPDATA/CWD dirs, `e2_runs_results.json` scratch JSONs, and `build/e2_baseline_manifest_tmp.json` removed. `__pycache__` count = `0`.
- Final protected manifest check: all `392` manifest files `0` sha256/size/`mtime_ns` mismatches both after `work/` cleanup and re-verified after deleting manifest (`post_bad=0`). Real APPDATA exact (`True`): `session.json` sha `43a08b7af9677957cbbfc0cf147bc16e8270297b70ab4840e3c3277f828fe66e` and `settings.json` sha `bbd0e9602e736af4b8d0f4e5ec406f9dffe132a232a0b6794d8811529292c43a` with exact sizes/mtimes; `Documents/TheStars` absent. `GATES.md` sha `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`. `HEAD` = `711f794cd4125ed0f62ec02428e72bd69c6680bd` (no commits/pushes). E0 and E1 baseline references under `build/optimization-ab/` untouched.

Retained intentional E2 files under `build/optimization-ab/experiments/e2/` (paths relative to `experiments/e2/`):
- `adjacent_checks.json` — `1,810` bytes
- `e2_ab_analysis.json` — `179,240` bytes
- `e2_runs_and_tests.json` — `10,759` bytes
- `variant/hardware/pixels/pixel_manifest.json` — `27,427` bytes
- `variant/noise_summary.json` — `159,180` bytes
- `variant/pixel_comparison_amd_vs_e1.json` — `28,704` bytes
- `variant/pixel_comparison_warp_vs_e1.json` — `28,692` bytes
- `variant/warp/pixels/pixel_manifest.json` — `27,416` bytes
- `variant/warp/timing/benchmark_report.json` — `144,399` bytes
- `variant/warp/timing/benchmark_report.md` — `12,002` bytes
- `variant/warp/timing/benchmark_summary.csv` — `17,645` bytes
- `variant/warp/timing/environment.json` — `4,544` bytes
- Totals: `168` files, `34,682,071` bytes (`34.682` MB) in `experiments/e2/` (plus `variant/hardware/repeat_(2, 3)/` CSV/MD/env files and all 36 `.png`/`.rgba.zlib` pairs inside both `pixels/` bundles — full file manifest derivable on disk).

**Explicit E2 Verdict: ACCEPT** (retained uncommitted in working tree per instruction). Raw grounds: (1) HorizontalBlur mean gain `+43.45%` and VerticalBlur mean `+43.40%` with minimum `gain/SE_diff` > `27x`/`42x`; SoftHdr total GPU mean gain `+13.00%` (1440p mean `+12.75%`, range `+4.88%` to `+25.09%`, minimum total `gain/SE_diff` `17.46`) while unchanged `StarSplat` control mean gain ~`0%` (`-0.02%`); (2) Classic pixels `18/18` bit-identical on AMD and WARP, SoftHdr pixel diffs bounded at max `2/255`, mean <= `0.000058`, RMS <= `0.00763`, <`0.017%` pixels changed with near-balanced ±1 LSB distribution, deterministic across 3 repeats, and visually indistinguishable bloom in inspected 1440p images; (3) focused and full Debug/Release CTests pass (`38/38` each) with no golden updates, and external consumer / generator smoke checks pass.

### E3 Experiment — Per-Frame Uniform Precomputation — Raw Evidence and REVERT Verdict (2026-12-26)

- Baseline commit: `ba7002b0fe10277c1ae0bbd6abd93f62cf6ab75f` (accepted E2). Scope E3 only. `GATES.md` untouched (`834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`). No commits/pushes. E4 not begun.

**Verdict: REVERT** — candidate executed and measured, then production changes reverted cleanly via `git restore --source=HEAD -- <6 candidate files>` back to `ba7002b`. After revert and post-revert CTest, `git diff --name-only` across all tracked files (other than this `PROGRESS_LOG.md` log record appended afterwards) is empty and `HEAD` is `ba7002b0fe10277c1ae0bbd6abd93f62cf6ab75f`.

#### Candidate Implemented (Measured Before Revert)

- Precomputed once per `D3D11Renderer::Render` on CPU: `starTanHalfFovY = std::tan(camera.VerticalFovRadians * 0.5f)`, selected `SigmaPixels` (`angularSigma = settings.AngularSigma * (3.14159265f/10800.0f) * TargetHeight / (2.0f*TanHalfFovY)` when Angular else `LegacyPixelSigma`, with non-finite fallback `0.5f` and `std::clamp(..., 0.5f, 100.0f)`), and `ExposureScale = std::exp2(settings.Exposure)`. Packed into `StarSplatConstants` `c4` (`TanHalfFovY` packoffset `c4.x` byte 64, `SigmaPixels` `c4.y` byte 68, `ExposureScale` `c4.z` byte 72, `ReservedPad` `c4.w` byte 76) with C++ `static_assert` byte offsets updated and CB total size unchanged at `96` bytes (`ByteWidth` and factory call counts unchanged).
- `StarSplat.vert.hlsl` removed per-vertex `ComputeSigmaPixels()` and used CB `TanHalfFovY`, `SigmaPixels`, `ExposureScale` directly; kept `VerticalFovRadians` and `TanHalfFovY` finite/positive validation, `ExposureScale` finite validation, all culling logic, rotation (`RotateCatalogDirection`) and magnitude-to-flux (`pow(10.0f, -0.4f * star.ApparentMagnitude)`) in shader for E4/E5. CPU `ProjectStar` (`src/Core/Rendering/StarProjection.cpp`) completely untouched. CBuffer constant upload count per render unchanged (`5` SoftHdr CB Maps -> native safety `totalCbCases` stayed `6`, factory stages unchanged).
- Candidate file SHAs (before revert — full file SHAs and contents no longer in working tree after revert; recorded in `e3_candidate_files.json`):
- `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` -> `0af3fdd3bab34987e53091044ee6bbc499d19e0638d5d61c1a2746bb92b961e7`
- `shaders/ShaderLayout.hlsli` -> `49ac01f4d72b33ccfbefd4a0e0b4539b8e98ee8820de5ade795d3bc27addf4a8`
- `shaders/StarSplat.vert.hlsl` -> `ec3899b45023b178dcdebd2182c77ce877b80bbedacbf924a7434b2c210d5581`
- `docs/INTEGRATION.md` -> `5ac59845251880efcc08d8df337e21dd45766d0907ce34d10dc99b16898d1aea`
- `docs/PERFORMANCE.md` -> `cb951ee4f67cd9787fb4844ee3f79285c0be942915e5f943ae688114761a9c7c`
- `CHANGELOG.md` -> `f71d8a7f7e9360fd13417cebd856e4496f5e9b07e728db1f2c4d9c61283b6b6f`

#### Tests, Consumer, Smoke on E3 Candidate (Before Revert)

- Candidate builds: Release `rc=0` (`8.95s`, `0` `warning C`, `0` errors), Debug `rc=0` (`6.84s`, `0` `warning C`, `0` errors).
- Candidate focused CTest (10 suites): Release `10/10` PASS (CTest `52.36s`), Debug `10/10` PASS (CTest `115.03s`). Candidate full CTest Debug `38/38` (`rc=0`, `199.5s`), Release `38/38` (`rc=0`, `89.35s`) — all FOV/sigma/culling/golden tests passed with no golden updates.
- Candidate temp install (`rc=0`, deleted): external `find_package` consumer cfg/build/run `rc=[0, 0, 0]`, exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`; installed `TheStarsGenerator --version` `rc=0` and `--smoke` `rc=0` exact `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` on install prefix `RealSky.bin`.

#### Post-Revert Verification (E2 Baseline Restored)

- `git restore --source=HEAD` of the 6 candidate files -> `git diff --name-only` before appending log = `[]` (empty). Post-revert Release build `rc=0` (`8.55s`), Debug build `rc=0` (`6.53s`). Post-revert full CTest: Debug `38/38` (`rc=0`, wall `207.52s`, CTest `Total Test time (real) = 207.47 sec`), Release `38/38` (`rc=0`, wall `92.8s`, CTest `Total Test time (real) =  92.75 sec`). `test_doc_audit.py` post-revert `OK`. CTest mtime side effects restored (`0` `c28` mtimes restored; `0` sha mismatches).

#### A/B Execution (3 E3 AMD Repeats at 20 Warmup / 120 Measured Frames vs Retained E2 Baseline; WARP Pixel Coverage)


`hw_e3_1` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e3_raw\hw_repeat_1 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\hardware\repeat_1
```

`hw_e3_2` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e3_raw\hw_repeat_2 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\hardware\repeat_2
```

`hw_e3_3` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e3_raw\hw_repeat_3 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\hardware\repeat_3
```

`warp_e3` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver warp --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 2 --frames 4 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e3_raw\warp --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\warp\timing
```

| E3 run | rc | Wall (s) | warmup/frames | `complete`/`referenceGrade` | Stdout | APPDATA/CWD files |
|---|---:|---:|---|---|---|---|
| `hw_e3_1` | 0 | 10.88 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\hardware\repeat_1` | 0/0 |
| `hw_e3_2` | 0 | 10.73 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\hardware\repeat_2` | 0/0 |
| `hw_e3_3` | 0 | 10.68 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\hardware\repeat_3` | 0/0 |
| `warp_e3` | 0 | 60.24 | 2/4 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e3\variant\warp\timing` | 0/0 |

E3 cross-repeat pixel SHA identity: repeat 2 vs 1 = `36/36`, repeat 3 vs 1 = `36/36` (deterministic). Pack walls `26.86s` (AMD) and `25.81s` (WARP); pixel compare walls `64.23s` (AMD vs E2) and `64.00s` (WARP vs E2). Exact tool command lists in `e3_runs_and_tests.json`.

#### Pixel Comparison vs E2 Same-Driver Baseline and CPU-vs-GPU Arithmetic Explanation

- AMD: `0/36` scenarios bit-identical. Worst `maxAbsDiffByte = 3` (`3/255`), `worstMeanAbsDiffByte = 0.000056584` bytes, `worstRmsByte = 0.007670`. Max changed-pixel fraction `0.000155285` (`0.01553%`). Signed channel diff histogram: `{'-1': 3790, '1': 3620, '-2': 53, '2': 48, '3': 1}`.
- WARP: `0/36` scenarios bit-identical. Worst `maxAbsDiffByte = 3` (`3/255`), `worstMeanAbsDiffByte = 0.000312500` bytes, `worstRmsByte = 0.017993`. Max changed-pixel fraction `0.000848283` (`0.08483%`). Signed channel diff histogram: `{'-1': 19406, '1': 19294, '2': 254, '-2': 310, '3': 5, '-3': 7}`.
- CPU-vs-GPU arithmetic difference explanation: in E2 and earlier, HLSL computed `tan(VerticalFovRadians * 0.5f)` and `exp2(Exposure)` using GPU shader intrinsics per vertex. E3 replaced those with CPU CRT `std::tan(float)` and `std::exp2(float)` (`exp2f`) computed once on CPU and passed via CB. CRT libm-style `tanf`/`exp2f` and fxc/GPU intrinsic `tan`/`exp2` differ by ~1 ULP of float32 rounding. That ~1 ULP difference in `tanHalfFovY` slightly shifts projected `ndcX`/`ndcY` (and hence star quad corner positions in NDC/pixel space and PSF sampling) and `angularSigmaPx` slightly shifts `SigmaPixels`, while ~1 ULP difference in `exp2(Exposure)` slightly scales `colorFlux` on every star. Consequently even `Classic` scenarios (whose GPU code path otherwise did not change) are no longer bit-identical (`0/36` bit-identical overall, small ±1..±3 LSB balanced shifts on a tiny fraction of pixels: `>= 99.92%` pixels identical on WARP and `>= 99.98%` on AMD). Validation/clamp/fallback rules and CPU `ProjectStar` were preserved (tests passed), and changes are pure arithmetic-source rounding differences, not a visual change.
- Visual inspection via `ReadMediaFile` of 1440p images: E2 baseline `experiments/e2/variant/hardware/pixels/2560x1440_bundled400k_softhdr_legacy.png` vs E3 candidate `experiments/e3/variant/hardware/pixels/2560x1440_bundled400k_softhdr_legacy.png` — visually indistinguishable star positions/brightness/bloom; also inspected E3 candidate WARP `experiments/e3/variant/warp/pixels/2560x1440_proc50k_softhdr_legacy.png` (`2560x1440`, `78,913` B) — clean star points, no artifacts.

#### Timing A/B vs E2 Baseline (StarSplat, Total GPU, CPU Submit, Frame Interval)

- `StarSplat` pass `gainPct` (positive = faster) across all 36 scenarios mean/min/max = `[0.036, -1.2116, 1.0737]` (Classic mean `+0.0663%`, SoftHdr mean `+0.0058%`); StarSplat `gain/SE_diff` min/median/max = `[2.3036, -1.6775, 11.4704]`. E2 baseline StarSplat median pass relSD `0.0249%` vs E3 variant median pass relSD `0.0224%` — precomputed uniform values produced **no consistent StarSplat GPU speedup** (`+0.036%` mean on `0.04–0.53 ms` pass = ~`0.000015 ms` change, lost in run-to-run variation and mixed signs).
- Total `gpuTotalMs` gainPct mean/min/max = `[-0.2953, -1.8144, 0.9367]` (mean `-0.295%` — slightly slower, no improvement; SoftHdr mean `-0.3685%`); mean GPU total base `0.519830` ms vs variant `0.521524` ms. `cpuSubmitMs` gainPct mean/min/max = `[2.3749, -9.3241, 14.1378]` (mean `+2.37%` of tiny ~`0.011 ms` = `+0.00026 ms` absolute; mean base `0.01143` ms vs variant `0.01115` ms; min/max `-9.32%` to `+14.14%` mixed signs on microsecond CPU submit noise). `frameIntervalMs.mean` gainPct mean/min/max = `[0.8904, -0.8428, 3.9151]`.
- Why neutral: per-vertex expressions `tan(VerticalFovRadians*0.5f)`, `ComputeSigmaPixels()`, and `exp2(Exposure)` depend only on uniform constant-buffer values (`fxc /O3` and/or GPU driver uniform-scalar path already amortizes/hoists constant-only math so it is not on the per-instance throughput critical path, or costs no extra cycles relative to star rotation/dot products and splat setup). Moving them to CPU adds per-frame CPU transcendental work without reducing measured GPU `StarSplat` or total GPU time — matching prompt's revert condition 'Revert if driver optimization already makes this neutral'.

| Scenario ID | E2 StarSplat ms | E3 StarSplat ms | StarSplat gain % | StarSplat gain/SE | Total GPU gain % | CPU submit E2 ms | CPU submit E3 ms | Frame interval gain % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_classic_legacy` | 0.05550 | 0.05612 | -1.10 | -0.1 | -1.39 | 0.0101 | 0.0098 | +0.36 |
| `1920x1080_proc50k_classic_angular` | 0.04600 | 0.04572 | +0.62 | +1.0 | +0.44 | 0.0101 | 0.0096 | +2.07 |
| `1920x1080_proc50k_softhdr_legacy` | 0.04678 | 0.04734 | -1.21 | -0.3 | -1.81 | 0.0121 | 0.0119 | +2.17 |
| `1920x1080_proc50k_softhdr_angular` | 0.04574 | 0.04573 | +0.01 | +0.8 | +0.26 | 0.0129 | 0.0118 | +3.92 |
| `1920x1080_proc500k_classic_legacy` | 0.53303 | 0.53370 | -0.12 | -1.7 | -0.57 | 0.0112 | 0.0100 | +2.23 |
| `1920x1080_proc500k_classic_angular` | 0.53317 | 0.53338 | -0.04 | -1.5 | -0.42 | 0.0111 | 0.0100 | +2.19 |
| `1920x1080_proc500k_softhdr_legacy` | 0.53400 | 0.53381 | +0.03 | +3.0 | -0.39 | 0.0139 | 0.0120 | +2.90 |
| `1920x1080_proc500k_softhdr_angular` | 0.53395 | 0.53379 | +0.03 | +2.3 | -0.34 | 0.0130 | 0.0120 | +1.78 |
| `1920x1080_bundled400k_classic_legacy` | 0.42463 | 0.42451 | +0.03 | +0.8 | +0.00 | 0.0108 | 0.0099 | +2.24 |
| `1920x1080_bundled400k_classic_angular` | 0.42473 | 0.42457 | +0.04 | +0.5 | -0.35 | 0.0105 | 0.0104 | +0.45 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.42524 | 0.42511 | +0.03 | +2.6 | -0.25 | 0.0124 | 0.0129 | -0.11 |
| `1920x1080_bundled400k_softhdr_angular` | 0.42526 | 0.42509 | +0.04 | +2.9 | -0.53 | 0.0124 | 0.0119 | +1.26 |
| `2560x1440_proc50k_classic_legacy` | 0.04395 | 0.04348 | +1.07 | +1.2 | +0.94 | 0.0099 | 0.0094 | +1.69 |
| `2560x1440_proc50k_classic_angular` | 0.04032 | 0.04021 | +0.26 | +0.7 | +0.18 | 0.0100 | 0.0095 | +1.96 |
| `2560x1440_proc50k_softhdr_legacy` | 0.03924 | 0.03903 | +0.55 | +2.7 | -0.08 | 0.0119 | 0.0116 | +1.88 |
| `2560x1440_proc50k_softhdr_angular` | 0.03911 | 0.03906 | +0.14 | +0.7 | -0.34 | 0.0119 | 0.0115 | +1.56 |
| `2560x1440_proc500k_classic_legacy` | 0.52983 | 0.52956 | +0.05 | +4.9 | -0.30 | 0.0106 | 0.0100 | +0.52 |
| `2560x1440_proc500k_classic_angular` | 0.52983 | 0.52966 | +0.03 | +1.5 | -0.44 | 0.0105 | 0.0100 | +0.25 |
| `2560x1440_proc500k_softhdr_legacy` | 0.52976 | 0.52956 | +0.04 | +3.8 | -0.30 | 0.0127 | 0.0124 | -0.15 |
| `2560x1440_proc500k_softhdr_angular` | 0.52982 | 0.52955 | +0.05 | +5.1 | -0.43 | 0.0124 | 0.0132 | -0.84 |
| `2560x1440_bundled400k_classic_legacy` | 0.42057 | 0.42026 | +0.07 | +1.1 | -0.27 | 0.0101 | 0.0102 | -0.05 |
| `2560x1440_bundled400k_classic_angular` | 0.42068 | 0.42036 | +0.08 | +3.4 | -0.67 | 0.0100 | 0.0101 | -0.43 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.42040 | 0.42025 | +0.03 | +3.0 | -0.04 | 0.0124 | 0.0124 | +0.34 |
| `2560x1440_bundled400k_softhdr_angular` | 0.42027 | 0.42019 | +0.02 | +1.3 | +0.08 | 0.0121 | 0.0119 | +0.80 |
| `3840x2160_proc50k_classic_legacy` | 0.04179 | 0.04179 | -0.02 | -0.2 | -0.30 | 0.0098 | 0.0099 | -0.51 |
| `3840x2160_proc50k_classic_angular` | 0.04182 | 0.04178 | +0.10 | +1.6 | +0.33 | 0.0098 | 0.0097 | +0.56 |
| `3840x2160_proc50k_softhdr_legacy` | 0.04184 | 0.04175 | +0.21 | +10.5 | +0.01 | 0.0122 | 0.0118 | +0.84 |
| `3840x2160_proc50k_softhdr_angular` | 0.04181 | 0.04181 | +0.01 | +0.1 | -0.74 | 0.0126 | 0.0116 | +2.28 |
| `3840x2160_proc500k_classic_legacy` | 0.52992 | 0.52973 | +0.04 | +2.1 | -0.19 | 0.0110 | 0.0105 | +0.88 |
| `3840x2160_proc500k_classic_angular` | 0.52992 | 0.52977 | +0.03 | +4.0 | -0.49 | 0.0105 | 0.0115 | +0.13 |
| `3840x2160_proc500k_softhdr_legacy` | 0.52990 | 0.52978 | +0.02 | +5.1 | -0.52 | 0.0128 | 0.0134 | -0.51 |
| `3840x2160_proc500k_softhdr_angular` | 0.52990 | 0.52979 | +0.02 | +2.9 | -0.47 | 0.0127 | 0.0127 | -0.05 |
| `3840x2160_bundled400k_classic_legacy` | 0.42110 | 0.42103 | +0.02 | +1.3 | -0.15 | 0.0100 | 0.0105 | -0.33 |
| `3840x2160_bundled400k_classic_angular` | 0.42117 | 0.42102 | +0.04 | +3.5 | -0.34 | 0.0103 | 0.0102 | +0.28 |
| `3840x2160_bundled400k_softhdr_legacy` | 0.42115 | 0.42105 | +0.02 | +1.1 | -0.29 | 0.0123 | 0.0130 | -0.54 |
| `3840x2160_bundled400k_softhdr_angular` | 0.42124 | 0.42099 | +0.06 | +11.5 | -0.44 | 0.0125 | 0.0125 | +0.06 |

#### Final Preservation, Cleanup, and Retained Evidence Paths

- Production source state after revert: `git diff --name-only` = `[]` before `PROGRESS_LOG.md` update (only `PROGRESS_LOG.md` modified in tracked tree after this write). `HEAD` = `ba7002b0fe10277c1ae0bbd6abd93f62cf6ab75f` (no commits/pushes). `GATES.md` sha256 `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` unchanged. Real APPDATA exact (`True`); `Documents/TheStars` absent. All `560` protected files (E0 baseline, E1, E2 variant reports/pixels, prior `build/` dirs, `GATES.md`) verified `0` sha256/size/`mtime_ns` mismatches after `work/` cleanup and before deleting manifest.
- Cleanup: `work/` now contains ONLY `build` (isolated build tree rebuilt at clean reverted E2 baseline for E4). Temporary raw captures, install prefix, consumer dirs, smoke dirs, isolated APPDATA/CWD dirs, logs/JUnit and scratch JSONs removed after transcription into `experiments/e3/`; `build/e3_baseline_manifest_tmp.json` and `build/e3_fin_tmp.py` removed; `__pycache__` = `0`.

Retained E3 evidence under `build/optimization-ab/experiments/e3/` (`169` files, `34,664,484` bytes = `34.664` MB):
- `experiments/e3/adjacent_checks.json` — `641` bytes
- `experiments/e3/e3_ab_analysis.json` — `157,638` bytes
- `experiments/e3/e3_candidate_files.json` — `765` bytes
- `experiments/e3/e3_runs_and_tests.json` — `11,253` bytes
- `experiments/e3/variant/` (`165` files incl. nested repeat report dirs / pixel bundles — full layout mirrors E2 `variant/` structure: `hardware/repeat_{1,2,3}/` 4 reports each, `hardware/pixels/` 73 files, `warp/timing/` 4 reports, `warp/pixels/` 73 files, plus `noise_summary.json`, `pixel_comparison_amd_vs_e2.json`, `pixel_comparison_warp_vs_e2.json`)

### E4 Experiment — Upload-Time Catalog Rotation — Raw Evidence and REVERT Verdict (2026-12-26)

- Baseline commit: `3a16b80c3826b984b64c7f1cfc6259c9d31df61f` (current accepted runtime: E2 at `3a16b80`, E3 reverted). Verified `HEAD` = `3a16b80...` at E4 start and after revert. Scope E4 only; E5 not begun. `GATES.md` untouched (`834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`). No commits/pushes.

**Verdict: REVERT** — candidate implemented, benchmarked, pixel-compared (including non-zero catalog rotation), and fully tested, then reverted via `git restore --source=HEAD -- <6 candidate files>` back to `3a16b80`. Grounds: (1) GPU timing is neutral / no improvement beyond noise (`StarSplat` pass gainPct mean `-0.4616%`, median `+0.0352%`, mean pass time base `0.332316` ms vs variant `0.332469` ms; total GPU `gpuTotalMs` gainPct mean `-0.436%`, median `-0.0331%`); (2) measurable CPU upload cost regression from rotating every star on CPU during `SetCatalog` (`+5.09%` mean / `+5.24%` median on 50k, `+5.66%` mean on 400k, `+1.70%` mean on 500k); (3) non-zero rotations are not bit-exact vs E2 (`RealSky.bin` rotated `(290, 0, 23.33)` max `2/255` LSB diff, ~`169`/`165` pixels of `3,686,400` changed) because CPU `RotateDirection` and HLSL `RotateCatalogDirection` round differently by ~1 float ULP. Prompt rule: "Revert if neutral or harmful" / "Revert the candidate if no performance improvement beyond noise". After revert and post-revert tests, `git diff --name-only` was `[]` before appending this log; only `PROGRESS_LOG.md` is modified in the tracked tree.

#### Candidate Implemented (Measured Before Revert)

- `D3D11Renderer::SetCatalog` filled GPU `dst.Direction` with Core `RotateDirection(star.Direction, catalog.Metadata().Rotation)` during upload. `Impl_->StoredCatalog` kept the unrotated catalog and `Impl_->CatalogRotation` still stored `candidateRotation` for the CPU cached visible-count loop (`RotateDirection(star.Direction, Impl_->CatalogRotation)`), which is therefore unchanged. `Render` uploaded `StarSplatConstants` `RotationX/Y/Z` as `0.0F` (CB fields retained at `c5.x/y/z` bytes 80/84/88).
- `shaders/StarSplat.vert.hlsl` removed `RotateCatalogDirection` and used `star.Direction` directly (`worldDirection`) in view-space dot products and validation; CPU rotation done once per catalog upload instead of per vertex per frame.
- `shaders/ShaderLayout.hlsli` renamed `c5.x` CB field to `ReservedRotationPad` (offset 80, unused pad; `CatalogCount` remains `c5.w` byte 92, CB size 96 bytes, `static_assert` offsets unchanged). Header comment (`D3D11Renderer.h`), `docs/INTEGRATION.md` §5.2 (upload-time rotation, `BuildCompensatedCamera` delta compensation, single rotation across cubemap/export/save-restore), and `CHANGELOG.md` `Unreleased` updated to match. Temporary upload/RealSky C++ measurement harness targets were removed from root `CMakeLists.txt` before final clean candidate builds (`CMakeLists.txt` diff ``) and orphan harness exes deleted from `work/build/Release`.
- Candidate file SHA-256 before revert (recorded in `e4_candidate_files.json`):
- `CHANGELOG.md` -> `281bb10ce0d2a450d3809cdee6c46440301e56c1b6096490d1f68583fd31906b`
- `docs/INTEGRATION.md` -> `9ddafeb8882b2031a7c361968bb1a4f449b3cbf291f1c4fb36e61f8078607d0f`
- `include/TheStars/D3D11/D3D11Renderer.h` -> `89eb3ea44dbd8d662154ab40cc16aae9780682b626bc707cd27964c9fbe138a9`
- `shaders/ShaderLayout.hlsli` -> `9f0f520fdfd500ad559e4b795130136af08390b7cbff185fe3df9900eecd7ccd`
- `shaders/StarSplat.vert.hlsl` -> `ce9bfc7b463f900c097b402d8ba4a3d4fa03da6859c643ebbbb126388286510f`
- `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` -> `4b94833f2c88be7a8b9f73fc1c71f49e8e1952a948ea32d018b73b3e92484fbb`

#### Tests, Consumer, Smoke, and Adjacent Checks on E4 Candidate (Before Revert)

- Candidate builds: Release and Debug `cmake --build ... --parallel` both `rc=0`, `0` `warning C` lines (clean rebuilds after temporary harness CMake targets removed). Focused CTest 11 suites (GpuTimer/Renderer/State/NativeSafety/Resource/Cubemap/Wic/BenchmarkRunner/Export/BenchmarkCli/`Generator.ShellSmoke`): Release `11/11` PASS (`rc=0`, CTest `Total Test time (real) = 51.96 sec`), Debug `11/11` PASS (`rc=0`, CTest `Total Test time (real) = 143.99 sec`). Full CTest on candidate: Debug `38/38` PASS (`rc=0`, wall `204.03s`, CTest `204.01s`), Release `38/38` PASS (`rc=0`, wall `92.87s`, CTest `92.84s`) — includes `D3D11CubemapTests` (`TestCatalogRotationApplies` centroid check), `ExportTests`, and `Generator.ShellSmoke` (rotation/export/save-restore checks). `python -B tests/Python.Tests/test_doc_audit.py` `rc=0` (`Ran 9 tests ... OK`, 9/9).
- Adjacent checks (`adjacent_checks.json`, measured on E4 candidate via temporary install prefix): install `rc=0`; external `find_package` consumer cfg/build/run `rc=[0, 0, 0]`, exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, consumer CWD files `[]`; installed `TheStarsGenerator --version` `rc=0` stdout `'TheStars Generator 0.1.0\n'`; `--smoke` `rc=0` exact stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`; uses installed `RealSky.bin` = `True`; isolated APPDATA entries created = `0`; smoke rotation/upload metrics `{"rotationFrameUploadsAdded": 0, "tempExportUploads": 1, "exportRestoreUploads": 1, "postExportFrameWithoutReupload": 1}` (`rotationFrameUploadsAdded=0` confirms interactive rotation edits do not re-upload catalog, `tempExportUploads=1` and `exportRestoreUploads=1` show export path uploads/restores once).

#### Single-Rotation Invariants (Composition, Cubemap, Export, Save/Restore, Visible Count)

- `src/Composition.cpp` (unmodified by candidate) tracks `uploadedRotation = frameView.ActiveCatalog->Metadata().Rotation` (or `{}` for unrotated) and computes `renderCamera = BuildCompensatedCamera(baseCamera, uploadedRotation, frameView.Rotation)`. `BuildCompensatedCamera` multiplies camera basis vectors by `m = EulerToMatrix(uploadedRotation) * TransposeMatrix(EulerToMatrix(viewRotation))`; since `dot(m*b, d) = dot(b, m^T*d)`, view-space dot products apply `m^T` (net `R_view * R_uploaded^T`) to star directions. In baseline E2, shader applies `R_uploaded` then camera compensation applies `R_view * R_uploaded^T` -> net `R_view` applied to unrotated star direction. In E4 candidate, CPU already applied `R_metadata == R_uploaded` to `star.Direction` at upload and CB rotation is `0`, so camera compensation applies the exact same `R_view * R_uploaded^T` -> net `R_view` applied once to the original direction. No double rotation and no `Composition.cpp` change required.
- Interactive view/session rotation changes only `frameView.Rotation` (compensated camera basis), so `rotationFrameUploadsAdded = 0` in generator smoke — matching baseline behavior where CB rotation was also fixed to catalog metadata rotation. Cubemap `RenderCubemapFace` calls the same `Render` path, verified by `D3D11CubemapTests` (`TestCatalogRotationApplies` checks rotated star face centroid within 2 px). Export (`ExportTests` including rotation parity cases) and generator smoke export/save-restore (`tempExportUploads=1`, `exportRestoreUploads=1`, `postExportFrameWithoutReupload=1`) all passed. Cached visible count still uses `StoredCatalog` + `CatalogRotation` CPU `RotateDirection` (identical to baseline).

#### Post-Revert Verification (E2 Baseline `3a16b80` Restored)

- `git restore --source=HEAD --` of the 6 candidate files -> `git diff --name-only` = `[]` and `HEAD` = `3a16b80c3826b984b64c7f1cfc6259c9d31df61f`. `e4_adj_and_revert.py` rebuilt Release and Debug in `work/build` immediately after restore (`rc=0` both, asserted). Independent confirming rebuilds afterwards: Release `rc=0` wall `2.03s`, Debug `rc=0` wall `2.29s` (`post_revert_verification.json`). Post-revert full CTest: Debug `38/38` (`rc=0`, wall `205.3s`, CTest `Total Test time (real) = 205.26 sec`), Release `38/38` (`rc=0`, wall `96.99s`, CTest `Total Test time (real) =  96.96 sec`). Post-revert `python -B tests/Python.Tests/test_doc_audit.py` `rc=0` (`Ran 9 tests in 0.229s`, `OK` = 9/9).

#### A/B Execution (3 E4 AMD Repeats at 20 Warmup / 120 Measured Frames vs Retained E2 Baseline; WARP Pixel Coverage)

`hw_e4_1` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e4_raw\hw_repeat_1 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\hardware\repeat_1
```

`hw_e4_2` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e4_raw\hw_repeat_2 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\hardware\repeat_2
```

`hw_e4_3` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 20 --frames 120 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e4_raw\hw_repeat_3 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\hardware\repeat_3
```

`warp_e4` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --driver warp --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --warmup 2 --frames 4 --budget-ms 30000 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e4_raw\warp --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\warp\timing
```

| E4 run | rc | Wall (s) | warmup/frames | `complete`/`referenceGrade` | Stdout | APPDATA/CWD files |
|---|---:|---:|---|---|---|---|
| `hw_e4_1` | 0 | 11.63 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\hardware\repeat_1` | 0/0 |
| `hw_e4_2` | 0 | 11.14 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\hardware\repeat_2` | 0/0 |
| `hw_e4_3` | 0 | 11.39 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\hardware\repeat_3` | 0/0 |
| `warp_e4` | 0 | 69.93 | 2/4 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e4\variant\warp\timing` | 0/0 |

E4 cross-repeat pixel SHA identity: repeat 2 vs 1 = `36/36`, repeat 3 vs 1 = `36/36` (deterministic across processes). Pack walls `25.70s` (AMD) and `25.33s` (WARP); pixel compare walls `64.68s` (AMD vs E2) and `63.51s` (WARP vs E2); noise summary tool `rc=0` wall `0.16s` (1 noise command(s)). All `rc=0`. Baseline = retained E2 AMD reports in `experiments/e2/variant/hardware/repeat_{1,2,3}/` and E2 pixels in `experiments/e2/variant/hardware/pixels` / `warp/pixels` (same driver/settings). Exact tool command lists in `e4_runs_and_tests.json`.

#### CPU Upload Cost Measurement (`SetCatalog` Wall Time)

- Method: Temporary standalone C++ harness linked against same isolated build libs; D3D11 hardware device; ResizeTarget(1920,1080); 4 warmup SetCatalog calls then 20 steady_clock-timed SetCatalog(catalog) calls per process; baseline = 2 process runs (40 samples/catalog), E4 = 3 process runs (60 samples/catalog). Includes CPU fill with/without RotateDirection + CreateStructuredBuffer + SRV + validation. Temporary CMake target and harness exes removed afterwards.
- Raw samples (all 5 JSON files including every `samplesMs` value and per-process stats) preserved in `upload_measurements.json` and embedded under `uploadMeasurementsRaw` in `e4_runs_and_tests.json`.

| Catalog | Stars | E2 samples (n) | E2 mean ms | E2 median ms | E4 samples (n) | E4 mean ms | E4 median ms | Mean delta ms | Mean delta % | Median delta ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `proc50k` | 50000 | 40 | 14.2238 | 13.9811 | 60 | 14.9480 | 14.7138 | +0.7241 | +5.09 | +0.7327 |
| `bundled400k` | 400000 | 40 | 103.6818 | 103.3410 | 60 | 109.5493 | 109.0125 | +5.8676 | +5.66 | +5.6715 |
| `proc500k` | 500000 | 40 | 300.0137 | 293.3630 | 60 | 305.1155 | 302.0095 | +5.1019 | +1.70 | +8.6465 |

| Catalog | E2 min–max ms | E4 min–max ms | E2 process run-mean ms (2 procs) | E4 process run-mean ms (3 procs) |
|---|---|---|---|---|
| `proc50k` | 13.1342–16.8904 | 14.1637–19.3623 | [13.951, 14.497] | [14.858, 14.806, 15.18] |
| `bundled400k` | 92.1781–127.5760 | 97.3466–151.5210 | [100.0, 107.364] | [104.835, 116.04, 107.772] |
| `proc500k` | 252.1370–430.1030 | 272.6420–359.2040 | [283.226, 316.801] | [285.708, 317.929, 311.709] |

- Interpretation: rotating 50k–500k `Vector3` directions with CPU Core `RotateDirection` (double trig -> float) adds per-star work and an extra pass over star directions inside `SetCatalog`. For 50k and 400k catalogs the process run means are cleanly separated (`13.951/14.497` vs `14.858/14.806/15.180` ms; `100.0/107.364` vs `104.835/116.04/107.772` ms), i.e. consistent upload slowdown of ~`0.72 ms` (`+5.09%`) and ~`5.87 ms` (`+5.66%`). For 500k, process run means overlap (`283.226/316.801` baseline vs `285.708/317.929/311.709` variant — first baseline process averaged `283.2` ms and first two variant processes `285.7`/`311.7` ms with high between-process variance), though pooled mean and median both increase (`+5.10` ms / `+1.70%` mean, `+8.65` ms median). Upload happens once per catalog/rotation change rather than per frame, so this regression is amortized at runtime, but there is no GPU frame-time win to pay for it.

#### Timing A/B vs Retained E2 Baseline (StarSplat, Total GPU, CPU Submit, Frame Interval)

- `StarSplat` pass `gainPct` (positive = faster) across all 36 scenarios mean/min/max = `[-0.4616, -14.7516, 0.62]` (median `+0.0352%`; Classic mean/min/max `[-0.791, -14.7516, 0.62]`; SoftHdr mean/min/max `[-0.1322, -2.2639, 0.0884]`). Mean `StarSplat` ms base `0.332316` vs variant `0.332469` (variant `+0.000153` ms slower on average). The `-14.75%` minimum outlier (`1920x1080_proc50k_classic_legacy`) is run-to-run bimodal noise: E2 base per-repeat means `[0.04823, 0.04687, 0.07141]` ms vs E4 variant `[0.05020, 0.06996, 0.07090]` ms. StarSplat `gain/SE_diff` (stored helper computed mean/min/max of per-scenario mean `gainOverSe` despite JSON key name `starSplatGainOverSeMinMedianMax`) = mean `1.7437`, min `-1.2369`, max `9.5403` — many scenarios < 2 SE or negative.
- Total `gpuTotalMs` gainPct mean/min/max = `[-0.436, -13.1193, 0.4989]` (median `-0.0331%`; SoftHdr mean/min/max `[-0.1294, -2.1469, 0.4989]`; mean base `0.519830` ms vs variant `0.520554` ms — slightly slower). `cpuSubmit` gainPct mean/min/max = `[-5.9364, -22.0168, 7.955]` (mean base `0.011432` ms vs variant `0.012106` ms — `cpuSubmit` slightly *higher* in variant, on ~0.01 ms timer noise). `frameIntervalMs` gainPct mean/min/max = `[-1.5064, -9.7307, 1.36]`.
- Why neutral: removing one catalog rotation (`3` trig evals / rotation matrix multiply per vertex) from `StarSplat.vert.hlsl` did not measurably reduce GPU pass time. Either `StarSplat` cost is dominated by splat rasterization/fill/PSF work rather than vertex ALU rotation (especially at 500k stars where vertex shader cost is small relative to quad raster/overdraw or uniform/fixed overhead), or driver/compiler already hoists/uniformizes enough of the work. Whatever the cause, measured GPU frame/pass time shows no improvement beyond noise, satisfying the REVERT condition.

| Scenario ID | E2 StarSplat ms | E4 StarSplat ms | StarSplat gain % | StarSplat gain/SE | Total GPU gain % | CPU submit E2 ms | CPU submit E4 ms | Frame interval gain % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_classic_legacy` | 0.05550 | 0.06369 | -14.75 | -0.8 | -13.12 | 0.0101 | 0.0105 | -9.73 |
| `1920x1080_proc50k_classic_angular` | 0.04600 | 0.04572 | +0.62 | +1.0 | +0.43 | 0.0101 | 0.0110 | +1.36 |
| `1920x1080_proc50k_softhdr_legacy` | 0.04678 | 0.04784 | -2.26 | -0.5 | -2.15 | 0.0121 | 0.0132 | -3.11 |
| `1920x1080_proc50k_softhdr_angular` | 0.04574 | 0.04598 | -0.54 | -1.1 | -0.54 | 0.0129 | 0.0126 | -0.51 |
| `1920x1080_proc500k_classic_legacy` | 0.53303 | 0.53324 | -0.04 | -1.2 | -0.20 | 0.0112 | 0.0108 | -0.01 |
| `1920x1080_proc500k_classic_angular` | 0.53317 | 0.53306 | +0.02 | +0.7 | -0.28 | 0.0111 | 0.0111 | +0.07 |
| `1920x1080_proc500k_softhdr_legacy` | 0.53400 | 0.53382 | +0.03 | +3.0 | -0.07 | 0.0139 | 0.0128 | +0.96 |
| `1920x1080_proc500k_softhdr_angular` | 0.53395 | 0.53382 | +0.02 | +2.1 | +0.04 | 0.0130 | 0.0128 | +0.59 |
| `1920x1080_bundled400k_classic_legacy` | 0.42463 | 0.42453 | +0.02 | +0.8 | +0.06 | 0.0108 | 0.0110 | -1.10 |
| `1920x1080_bundled400k_classic_angular` | 0.42473 | 0.42465 | +0.02 | +0.3 | -0.05 | 0.0105 | 0.0104 | -0.24 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.42524 | 0.42502 | +0.05 | +9.5 | -0.02 | 0.0124 | 0.0127 | -0.05 |
| `1920x1080_bundled400k_softhdr_angular` | 0.42526 | 0.42510 | +0.04 | +2.6 | -0.11 | 0.0124 | 0.0136 | -2.25 |
| `2560x1440_proc50k_classic_legacy` | 0.04395 | 0.04382 | +0.30 | +0.3 | -0.20 | 0.0099 | 0.0099 | -0.95 |
| `2560x1440_proc50k_classic_angular` | 0.04032 | 0.04062 | -0.75 | -0.8 | +0.34 | 0.0100 | 0.0100 | -3.45 |
| `2560x1440_proc50k_softhdr_legacy` | 0.03924 | 0.03921 | +0.08 | +0.2 | +0.28 | 0.0119 | 0.0121 | +0.87 |
| `2560x1440_proc50k_softhdr_angular` | 0.03911 | 0.03918 | -0.18 | -0.7 | -0.31 | 0.0119 | 0.0125 | -1.19 |
| `2560x1440_proc500k_classic_legacy` | 0.52983 | 0.52963 | +0.04 | +2.2 | -0.19 | 0.0106 | 0.0105 | -0.77 |
| `2560x1440_proc500k_classic_angular` | 0.52983 | 0.52963 | +0.04 | +1.6 | +0.15 | 0.0105 | 0.0097 | +0.65 |
| `2560x1440_proc500k_softhdr_legacy` | 0.52976 | 0.52949 | +0.05 | +5.4 | +0.16 | 0.0127 | 0.0133 | -2.05 |
| `2560x1440_proc500k_softhdr_angular` | 0.52982 | 0.52956 | +0.05 | +5.1 | -0.15 | 0.0124 | 0.0141 | -3.24 |
| `2560x1440_bundled400k_classic_legacy` | 0.42057 | 0.42030 | +0.07 | +2.8 | -0.32 | 0.0101 | 0.0109 | -1.52 |
| `2560x1440_bundled400k_classic_angular` | 0.42068 | 0.42041 | +0.06 | +2.8 | +0.21 | 0.0100 | 0.0103 | -1.28 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.42040 | 0.42023 | +0.04 | +1.5 | +0.21 | 0.0124 | 0.0129 | -0.70 |
| `2560x1440_bundled400k_softhdr_angular` | 0.42027 | 0.42017 | +0.02 | +1.5 | +0.22 | 0.0121 | 0.0128 | -1.11 |
| `3840x2160_proc50k_classic_legacy` | 0.04179 | 0.04179 | -0.00 | -0.0 | -0.03 | 0.0098 | 0.0104 | -1.88 |
| `3840x2160_proc50k_classic_angular` | 0.04182 | 0.04182 | -0.00 | -0.0 | +0.07 | 0.0098 | 0.0107 | -1.47 |
| `3840x2160_proc50k_softhdr_legacy` | 0.04184 | 0.04180 | +0.09 | +0.8 | +0.50 | 0.0122 | 0.0135 | -2.26 |
| `3840x2160_proc50k_softhdr_angular` | 0.04181 | 0.04183 | -0.04 | -0.4 | -0.26 | 0.0126 | 0.0134 | -1.18 |
| `3840x2160_proc500k_classic_legacy` | 0.52992 | 0.52972 | +0.04 | +2.8 | -0.31 | 0.0110 | 0.0128 | -1.44 |
| `3840x2160_proc500k_classic_angular` | 0.52992 | 0.52970 | +0.04 | +2.1 | +0.13 | 0.0105 | 0.0120 | -0.77 |
| `3840x2160_proc500k_softhdr_legacy` | 0.52990 | 0.52965 | +0.05 | +3.0 | +0.04 | 0.0128 | 0.0148 | -1.39 |
| `3840x2160_proc500k_softhdr_angular` | 0.52990 | 0.52978 | +0.02 | +2.4 | -0.24 | 0.0127 | 0.0146 | -1.82 |
| `3840x2160_bundled400k_classic_legacy` | 0.42110 | 0.42104 | +0.02 | +3.1 | +0.20 | 0.0100 | 0.0122 | -4.90 |
| `3840x2160_bundled400k_classic_angular` | 0.42117 | 0.42109 | +0.02 | +1.7 | -0.25 | 0.0103 | 0.0120 | -4.49 |
| `3840x2160_bundled400k_softhdr_legacy` | 0.42115 | 0.42099 | +0.04 | +2.4 | +0.10 | 0.0123 | 0.0142 | -3.18 |
| `3840x2160_bundled400k_softhdr_angular` | 0.42124 | 0.42098 | +0.06 | +6.6 | -0.03 | 0.0125 | 0.0138 | -0.69 |

#### Pixel Comparisons vs E2 Same-Driver Baseline and Rotated Real-Sky Check

- Benchmark scenarios (all 36 have `catalog.Metadata().Rotation == (0,0,0)`, where Core `RotateDirection` is exact identity and HLSL `RotateCatalogDirection` is identity): AMD `36/36` bit-identical (`allBitIdentical=True`, max/mean/RMS byte diff all `0`/`0.0`/`0.0`, compare wall `64.68s`); WARP `36/36` bit-identical (`allBitIdentical=True`, max/mean/RMS all `0`/`0.0`/`0.0`, compare wall `63.51s`). JSONs: `variant/pixel_comparison_amd_vs_e2.json` and `variant/pixel_comparison_warp_vs_e2.json`. E4 cross-process repeat pixels `36/36` identical.
- Because the 36 benchmark scenarios all use zero catalog rotation, a separate temporary `RealSkyRenderCheck` harness rendered bundled `assets/catalogs/RealSky.bin` (`109,400` stars, `Metadata().Rotation = (290, 0, 23.33)`) at `2560x1440` in Classic and SoftHdr on E2 baseline and E4 candidate (paired rebuild/swap, candidate SHAs verified restored afterwards). Comparison JSON `rotated_real_sky/rotated_realsky_comparison.json`:

| RealSky rotated `(290, 0, 23.33)` 2560x1440 | Bit-identical | Max byte diff | Mean byte diff | RMS byte | Changed RGB samples | Changed pixels (% of 3,686,400) | Same-process repeat identical (E2 / E4) |
|---|---|---:|---:|---:|---:|---:|---|
| `realsky_classic` | False | 2/255 | 0.0000156 | 0.0040006 | 171 | 169 (0.00458%) | True / True |
| `realsky_softhdr` | False | 2/255 | 0.0000151 | 0.0039091 | 166 | 165 (0.00448%) | True / True |

- Arithmetic explanation: Core CPU `RotateDirection` converts degrees to radians in `double` (`degToRad`) and uses `std::cos`/`std::sin` then multiplies/accumulates in `float`, whereas HLSL `RotateCatalogDirection` uses `radians()` and GPU/compile-time `cos`/`sin` intrinsics in `float`. On non-zero angles `(290, 0, 23.33)` these differ by ~1 float32 ULP in rotated directions, shifting star quad sample positions/PSF weights on a tiny subset of star pixels. Each side is deterministic within its own process (`e2SameProcessRepeatIdentical=True`, `e4SameProcessRepeatIdentical=True`) and across repeats. At `(0,0,0)` both paths are exact identity (`36/36` bit-identical).
- Visual inspection via `ReadMediaFile` of retained PNGs: `rotated_real_sky/e2_realsky_classic.png` (`92,941` B) vs `e4_realsky_classic.png` (`92,938` B), and `rotated_real_sky/e2_realsky_softhdr.png` (`93,596` B) vs `e4_realsky_softhdr.png` (`93,586` B) — visually indistinguishable rotated starfields with identical star positions, brightness, and bloom by eye. Pixel difference is sub-LSB rounding only, not a visual or transform error.

#### Final Preservation, Cleanup, and Retained Evidence Paths

- Production source state after revert: `git diff --name-only` = `[]` before `PROGRESS_LOG.md` update (`CMakeLists.txt` diff `''`). `HEAD` = `3a16b80c3826b984b64c7f1cfc6259c9d31df61f` (no commits/pushes). `GATES.md` sha256 `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` unchanged. Real APPDATA exact (`0` mismatches: `session.json` sha `43a08b7af9677957cbbfc0cf147bc16e8270297b70ab4840e3c3277f828fe66e` size `1652` mtime `1798273298328593300`, `settings.json` sha `bbd0e9602e736af4b8d0f4e5ec406f9dffe132a232a0b6794d8811529292c43a` size `370` mtime `1798273298322563700`); `Documents/TheStars` absent (`False`). All `729` protected files (E0 baseline, E1/E2/E3 experiment evidence, prior `build/` dirs, `GATES.md`) verified `0` sha256/size/`mtime_ns` mismatches before and after cleanup. CTest side effects on `build/c28-real-export` (`7` files: 1 recipe mtime + 6 cubemap PNGs sha/size/mtime) restored by running baseline `build/windows-msvc/tests/Release/ExportTests.exe` (`rc=0`) plus `os.utime` `mtime_ns` restoration (`7` mtimes restored), re-verified `0` mismatches. Manifest `build/e4_baseline_manifest_tmp.json` then deleted.
- Cleanup: `work/` contains ONLY `build` (isolated build tree rebuilt at clean reverted E2 baseline `3a16b80` for E5 if later requested). Removed `38` temporary entries from `work/` (raw captures, install prefix, consumer dirs, smoke dirs, isolated APPDATA/CWD dirs, logs/scratch JSONs, temp scripts, harness sources, `cand_backup`, etc.) after transcription into `experiments/e4/`. Removed `3` `__pycache__` dirs under `tools/` and `tests/` (verified `0` `__pycache__` remaining). Temp scripts `build/e4_post_revert_tmp.py`, `build/e4_clean_tmp.py`, and `build/e4_log_tmp.py` removed after final verification.

Retained E4 evidence under `build/optimization-ab/experiments/e4/` (`177` files, `35,018,513` bytes = `35.019` MB; plus all nested report/PNG bundles):
- `experiments/e4/adjacent_checks.json` — `817` bytes
- `experiments/e4/cleanup_and_preservation.json` — `2,042` bytes
- `experiments/e4/e4_ab_analysis.json` — `80,468` bytes
- `experiments/e4/e4_candidate_files.json` — `780` bytes
- `experiments/e4/e4_runs_and_tests.json` — `43,413` bytes
- `experiments/e4/post_revert_verification.json` — `18,929` bytes
- `experiments/e4/upload_measurements.json` — `10,601` bytes
- `variant/` — full E4 AMD `hardware/repeat_{1,2,3}/` benchmark reports, `hardware/pixels/` bundle, `warp/timing/` and `warp/pixels/` bundles, `noise_summary.json` (if present), `pixel_comparison_amd_vs_e2.json`, `pixel_comparison_warp_vs_e2.json` (same layout as E2/E3 `variant/`).
- `rotated_real_sky/` — `e2_realsky_classic.png`, `e4_realsky_classic.png`, `e2_realsky_softhdr.png`, `e4_realsky_softhdr.png`, `rotated_realsky_comparison.json`.

### E5 Experiment — Upload-Time Magnitude-to-Flux — Raw Evidence and REVERT Verdict (2026-12-26)

- Baseline commit: `fb426a4128645237cc069494b253dbbdb3befb50` (accepted E2 runtime plus E4 log commit; verified clean `HEAD` at E5 start and after revert). Scope E5 only; E6 not begun. `GATES.md` untouched (`834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`). No commits/pushes.

**Verdict: REVERT** — candidate implemented, benchmarked, pixel-compared (AMD & WARP), upload-timed, and fully tested, then reverted via `git restore --source=HEAD -- <5 candidate files>` back to `fb426a4`. Grounds: (1) no GPU performance improvement beyond noise: `StarSplat` pass `gainPct` mean **`-1.4032%`**, median **`+0.0506%`** (mean pass time E2 `0.332316` ms vs E5 `0.3355` ms, i.e. ~`3.2 µs` slower on average); total GPU `gpuTotalMs` `gainPct` mean **`-0.8864%`**, median **`-0.0091%`** (base `0.519830` ms vs variant `0.524267` ms). Small positive outliers on 500k (`+0.06%` to `+0.17%` = ~`0.4–0.9 µs`) are offset by negative scenarios and E5 process-level slow-run outliers (`-5.75%` and `-9.01%` on two 500k Classic Angular rows; E5 StarSplat repeat relSD median rose to `0.133%` overall / `0.121%` on 500k vs E2 baseline `0.025%` / `0.015%`). (2) Upload-time CPU `std::pow` adds CPU work without reliable upload gain (50k mean `+3.60%`, 400k mean `+5.56%` with overlapping run means; 500k mean `-2.12%` with heavily overlapping run means). (3) Pixel differences are tiny (max `1/255`, <= `2` pixels changed per scenario on WARP and `1` pixel on AMD) and visually nil, so image quality is not the blocker — the lack of measured speedup is. Prompt rule: "Revert if neutral or harmful". After revert and post-revert tests, `git diff --name-only` was `[]` before appending this log; only `PROGRESS_LOG.md` is modified in the tracked tree.

#### Candidate Implemented (Measured Before Revert)

- `GpuStarData` (internal struct in `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp`) field at byte offset `28` renamed from `ApparentMagnitude` to `Flux` with comment `// Precomputed pow(10, -0.4*ApparentMagnitude) at SetCatalog upload; original magnitude kept in StoredCatalog`; `offsetof(GpuStarData, Flux) == 28` `static_assert` updated; stride unchanged (`48` bytes, `Color` still offset 32, `TemperatureK` offset 44). `SetCatalog` loop computed `dst.Flux = std::pow(10.0F, -0.4F * star.ApparentMagnitude);` once per star after `CatalogValidator::Validate`. `StoredCatalog`, `SourceId`, `DistancePc`, `SpectralType`, `Flags`, `Direction`, `Color`, `TemperatureK` copies unchanged; public signatures unchanged.
- `shaders/ShaderLayout.hlsli` `StarData` field `ApparentMagnitude` -> `Flux` at offset 28 with matching comment (stride 48 bytes unchanged). `shaders/StarSplat.vert.hlsl` line 70 finite check uses `isfinite(star.Flux)` and line 110 uses `const float flux = star.Flux;` instead of `pow(10.0f, -0.4f * star.ApparentMagnitude)`. Line count unchanged (`133` lines), so documented line refs (`RotateCatalogDirection` 3–25, projection 98–103) unchanged. `colorFlux = star.Color * (flux * exp2(Exposure))`, `!isfinite(flux) || !all(isfinite(colorFlux))` cull, rotation, `ComputeSigmaPixels()`, and all other uniforms/culling unchanged. `docs/INTEGRATION.md` (§5 `SetCatalog` description and star flux model) and `CHANGELOG.md` `Unreleased` updated to match. Temporary `TheStarsUploadMeasure` CMake target and exe removed before clean candidate builds (`CMakeLists.txt` diff ``).
- Candidate file SHA-256 before revert (`e5_candidate_files.json`):
- `CHANGELOG.md` -> `ef04095314744dc4b797437d502557a1be5225e28d0134cad9cb7cdb4abedaef`
- `docs/INTEGRATION.md` -> `d4e0488372dd9c556a9e0a97d7f0759e577c340489be7d0dc9247576e7cbceda`
- `shaders/ShaderLayout.hlsli` -> `81541544920487f971327bbac7d90b789f4306ff80868c68f42b6382ffb59d4d`
- `shaders/StarSplat.vert.hlsl` -> `07a96bf5b34de5f8f00671e7615c913de3a65007e21e8231e5fb67779cc3231c`
- `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` -> `6d8a748b3fb89362ccffbed6523d4fb6c2fe700443ead7905d02c1484026a940`

#### Tests, Consumer, Smoke, and Adjacent Checks on E5 Candidate (Before Revert)

- Clean candidate builds (after removing temp harness target/exe): Release `rc=0` wall `5.99s` `warning C` = `0`; Debug `rc=0` wall `7.74s` `warning C` = `0`. Focused CTest 11 suites (GpuTimer/Renderer/State/NativeSafety/Resource/Cubemap/Wic/BenchmarkRunner/Export/BenchmarkCli/`Generator.ShellSmoke`): Release `11/11` PASS (`rc=0`, wall `56.69s`, `Total Test time (real) =  56.64 sec`), Debug `11/11` PASS (`rc=0`, wall `152.25s`, `Total Test time (real) = 152.21 sec`). Full CTest on candidate: Debug `38/38` PASS (`rc=0`, wall `201.01s`, `Total Test time (real) = 200.98 sec`), Release `38/38` PASS (`rc=0`, wall `89.3s`, `Total Test time (real) =  89.27 sec`). Candidate `python -B tests/Python.Tests/test_doc_audit.py` `rc=0` (`Ran 9 tests ... OK`, 9/9).
- Adjacent checks (`adjacent_checks.json`, E5 candidate install prefix): install `rc=0` (`0.34s`); external `find_package` consumer cfg/build/run `rc=[0, 0, 0]` (walls `[2.37, 3.86, 0.3]` s), exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, consumer CWD files `[]`; installed `--version` `rc=0` stdout `'TheStars Generator 0.1.0\n'`; `--smoke` `rc=0` stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`; uses installed `RealSky.bin` = `True`; isolated APPDATA entries = `0`; smoke rotation/upload metrics `{"rotationFrameUploadsAdded": 0, "tempExportUploads": 1, "exportRestoreUploads": 1, "postExportFrameWithoutReupload": 1}`.

#### Post-Revert Verification (Baseline `fb426a4` Restored)

- `git restore --source=HEAD --` of the 5 candidate files -> `git diff --name-only` = `[]` and `HEAD` = `fb426a4128645237cc069494b253dbbdb3befb50`. Post-revert full builds: Release `rc=0` wall `6.6s` (`warning C` = `0`), Debug `rc=0` wall `6.06s` (`warning C` = `0`). Post-revert full CTest: Debug `38/38` (`rc=0`, wall `199.9s`, CTest `Total Test time (real) = 199.87 sec`), Release `38/38` (`rc=0`, wall `88.47s`, CTest `Total Test time (real) =  88.44 sec`). Post-revert `python -B tests/Python.Tests/test_doc_audit.py` `rc=0` (`9/9 OK`).

#### A/B Execution (3 E5 AMD Repeats at 20 Warmup / 120 Measured Frames vs Retained E2 Baseline; WARP Pixel Coverage)

`hw_e5_1` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver hardware --warmup 20 --frames 120 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e5_raw\hw_repeat_1 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\hardware\repeat_1
```

`hw_e5_2` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver hardware --warmup 20 --frames 120 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e5_raw\hw_repeat_2 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\hardware\repeat_2
```

`hw_e5_3` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver hardware --warmup 20 --frames 120 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e5_raw\hw_repeat_3 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\hardware\repeat_3
```

`warp_e5` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver warp --warmup 2 --frames 4 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e5_raw\warp --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\warp\timing
```

| E5 run | rc | Wall (s) | warmup/frames | `complete`/`referenceGrade` | Stdout | APPDATA/CWD files |
|---|---:|---:|---|---|---|---|
| `hw_e5_1` | 0 | 11.47 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\hardware\repeat_1` | 0/0 |
| `hw_e5_2` | 0 | 11.24 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\hardware\repeat_2` | 0/0 |
| `hw_e5_3` | 0 | 11.56 | 20/120 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\hardware\repeat_3` | 0/0 |
| `warp_e5` | 0 | 63.78 | 2/4 | True/False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e5\variant\warp\timing` | 0/0 |

E5 cross-process raw RGBA SHA-256 identity (`*.rgba` recursive hash comparison): `36/36` (repeat 2 vs 1), `36/36` (repeat 3 vs 1). Tool walls (`benchmark_pixels.py`): pack AMD `25.75s`, pack WARP `25.10s`, noise `0.18s`, compare AMD vs E2 `61.88s`, compare WARP vs E2 `62.56s` (all `rc=0`). Exact tool command lists in `e5_runs_and_tests.json`. Retained baseline = `experiments/e2/variant/` (same machine/driver/settings, 20 warmup / 120 frames AMD, 3 process repeats).

#### CPU Upload Cost Measurement (`SetCatalog` Wall Time)

- Method: Same temporary C++ harness source as E4 (TheStarsUploadMeasure): D3D11 hardware device, ResizeTarget(1920,1080), 4 warmup SetCatalog calls then 20 steady_clock-timed SetCatalog(catalog) calls per process; baseline E2 = 3 process runs (60 samples/catalog), E5 = 3 process runs (60 samples/catalog). Harness links TheStarsCore/Application/Infrastructure/D3D11 and calls public SetCatalog (includes CatalogValidator, candidateCatalog copy, GPU struct fill with/without std::pow, CreateStructuredBuffer + SRV). Isolated APPDATA/CWD (0 files created). Temporary CMake target and exe removed before clean candidate builds.
- Raw `samplesMs` arrays from all 6 JSON files preserved in `upload_measurements.json` (also in `e5_runs_and_tests.json` via summary? Raw arrays in `upload_measurements.json`).

| Catalog | Stars | E2 n / mean / median ms | E5 n / mean / median ms | Mean Δ ms (%) | Median Δ ms | E2 run means ms (3 procs) | E5 run means ms (3 procs) |
|---|---:|---|---|---:|---:|---|---|
| `proc50k` | 50000 | 60 / 14.7435 / 14.1779 | 60 / 15.2748 / 15.0240 | +0.5313 (+3.60%) | +0.8461 | [14.3089, 16.1237, 13.7978] | [15.6812, 15.048, 15.0953] |
| `bundled400k` | 400000 | 60 / 103.7707 / 100.7610 | 60 / 109.5418 / 106.6985 | +5.7711 (+5.56%) | +5.9375 | [107.851, 102.041, 101.421] | [108.166, 114.693, 105.766] |
| `proc500k` | 500000 | 60 / 329.8705 / 325.2445 | 60 / 322.8859 / 303.0945 | -6.9846 (-2.12%) | -22.1500 | [347.877, 341.061, 300.673] | [287.69, 380.362, 300.606] |

- Interpretation: replacing magnitude copy with CPU `std::pow` during `SetCatalog` did not improve upload time — 50k and 400k pooled means/medians increased (`+0.53 ms` / `+5.77 ms`) with heavily overlapping 3-process run means (`proc50k` base `[14.309, 16.124, 13.798]` vs var `[15.681, 15.048, 15.095]`; `bundled400k` base `[107.851, 102.041, 101.421]` vs var `[108.166, 114.693, 105.766]`). `proc500k` pooled mean was lower (`-6.98 ms`, `-2.12%`) but process run means overlap widely (`[347.88, 341.06, 300.67]` vs `[287.69, 380.36, 300.61]`), dominated by per-process copy/allocation/buffer variance (`SetCatalog` copies `candidateCatalog` and allocates a 24 MB `gpuStars` vector + D3D11 buffer). Net: no reliable upload improvement; CPU `pow` cost is not free.

#### Timing A/B vs Retained E2 Baseline (StarSplat, Total GPU, CPU Submit, Frame Interval)

Per-scenario `baseMean`/`varMean` = mean of the 3 process-repeat means; `gainOverSe` = `(baseMean - varMean) / sqrt((sd(baseRuns)^2 + sd(varRuns)^2)/3)` (between-process SE across n=3 runs, same formula as E3/E4). E2 repeat noise from retained `experiments/e2/variant/noise_summary.json` and E5 repeat noise from `experiments/e5/variant/noise_summary.json` (`relativeSampleStddev` of the 3 process-run pass means).

| Group (n scenarios) | StarSplat gain % mean / med / min / max | StarSplat gain µs mean | StarSplat mean ms E2 -> E5 | StarSplat gain/SE mean / med / min / max | E2 repeat relSD % med (min–max) | E5 repeat relSD % med (min–max) | Total GPU gain % mean / med / min / max |
|---|---|---|---|---|---|---|---|
| All (36) | -1.4032 / +0.0506 / -12.9497 / +1.4299 | -3.184 | 0.332316 -> 0.335500 | +2.42 / +0.57 / -4.17 / +22.71 | 0.0249 (0.0016–24.85) | 0.1330 (0.0046–14.47) | -0.8864 / -0.0091 / -13.6787 / +2.2017 |
| Classic (18) | -1.7285 / +0.0277 / -12.9497 / +1.4299 | -4.698 | 0.332665 -> 0.337363 | +1.96 / +0.35 / -4.17 / +22.71 | 0.0377 (0.0063–24.85) | 0.1352 (0.0046–14.47) | -1.4274 / +0.0641 / -13.6787 / +0.9597 |
| SoftHdr (18) | -1.0779 / +0.0689 / -7.0353 / +0.2082 | -1.670 | 0.331967 -> 0.333637 | +2.88 / +1.52 / -2.50 / +21.33 | 0.0181 (0.0016–2.19) | 0.0860 (0.0092–11.16) | -0.3454 / -0.3853 / -5.8235 / +2.2017 |
| proc500k (12) | -1.1554 / +0.0763 / -9.0078 / +0.1744 | -6.122 | 0.531086 -> 0.537208 | +2.24 / +1.52 / -0.99 / +9.53 | 0.0153 (0.0016–0.05) | 0.1208 (0.0145–14.47) | -1.5347 / -0.6373 / -9.1429 / +0.1233 |
| bundled400k (12) | -0.5315 / +0.0534 / -7.0353 / +0.1286 | -2.233 | 0.422204 -> 0.424437 | +5.32 / +1.25 / -1.13 / +22.71 | 0.0224 (0.0042–0.11) | 0.0596 (0.0046–11.16) | -0.4174 / +0.2052 / -5.8235 / +0.7739 |
| proc50k (12) | -2.5226 / -1.3180 / -12.9497 / +1.4299 | -1.197 | 0.043658 -> 0.044854 | -0.30 / -0.24 / -4.17 / +5.22 | 0.3219 (0.0150–24.85) | 1.0105 (0.0108–12.42) | -0.7071 / +0.8625 / -13.6787 / +2.2017 |

- `cpuSubmitMs` gainPct mean/median/min/max = `[-6.7583, -6.548, -54.3841, 13.6977]` (base `0.011432` ms vs variant `0.012164` ms — slightly higher CPU submit). `frameIntervalMs` gainPct mean/median/min/max = `[-2.2482, -1.3219, -19.3179, 2.7919]` (mean base `0.618621` ms vs variant `0.6325+` — mean gain negative `-2.25%`).
- Scenarios with StarSplat `gainOverSe > 2`: `12/36`; `gainOverSe < -2`: `4/36`. Rows with positive `t` on tight 500k scenarios correspond to tiny `+0.06%` to `+0.17%` gains (`~0.3–0.9 µs` on `0.53 ms`), while two 500k Classic Angular rows had single slow E5 process-repeat runs (`v=[0.6225, 0.5296, 0.5288]` ms at 1440p and `0.57765 ms` mean at 4K) producing `-5.75%` and `-9.01%` mean gains (`t ≈ -0.99`). E5 repeat noise is higher than E2 baseline repeat noise on StarSplat (median relSD `0.133%` vs `0.0249%`), and overall mean gains are negative for both StarSplat (`-1.40%`) and total GPU (`-0.89%`). Why neutral: `pow(10, -0.4*mag)` per instance is vertex ALU work that is not the `StarSplat` bottleneck (raster/splat footprint/PSF setup and driver overhead dominate at `0.53 ms` for 500k stars), while moving `pow` to CPU upload adds CPU transcendental work once per catalog upload.

| Scenario ID | E2 StarSplat ms | E5 StarSplat ms | StarSplat gain % | StarSplat gain/SE | Total GPU gain % | CPU submit E2 ms | CPU submit E5 ms | Frame interval gain % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_classic_legacy` | 0.05550 | 0.06269 | -12.95 | -0.8 | -13.68 | 0.0101 | 0.0103 | -10.93 |
| `1920x1080_proc50k_classic_angular` | 0.04600 | 0.04534 | +1.43 | +1.6 | -0.18 | 0.0101 | 0.0101 | -0.17 |
| `1920x1080_proc50k_softhdr_legacy` | 0.04678 | 0.04886 | -4.45 | -0.7 | -3.86 | 0.0121 | 0.0124 | -1.70 |
| `1920x1080_proc50k_softhdr_angular` | 0.04574 | 0.04572 | +0.03 | +0.4 | -0.53 | 0.0129 | 0.0125 | +2.79 |
| `1920x1080_proc500k_classic_legacy` | 0.53303 | 0.53308 | -0.01 | -0.1 | -0.02 | 0.0112 | 0.0099 | +1.51 |
| `1920x1080_proc500k_classic_angular` | 0.53317 | 0.53312 | +0.01 | +0.1 | -0.61 | 0.0111 | 0.0101 | +1.51 |
| `1920x1080_proc500k_softhdr_legacy` | 0.53400 | 0.53355 | +0.08 | +2.8 | -0.30 | 0.0139 | 0.0120 | +2.01 |
| `1920x1080_proc500k_softhdr_angular` | 0.53395 | 0.53357 | +0.07 | +2.4 | +0.04 | 0.0130 | 0.0128 | +0.21 |
| `1920x1080_bundled400k_classic_legacy` | 0.42463 | 0.42453 | +0.02 | +0.3 | +0.26 | 0.0108 | 0.0100 | +1.84 |
| `1920x1080_bundled400k_classic_angular` | 0.42473 | 0.42457 | +0.04 | +0.4 | -0.17 | 0.0105 | 0.0161 | -1.92 |
| `1920x1080_bundled400k_softhdr_legacy` | 0.42524 | 0.42495 | +0.07 | +3.0 | -0.48 | 0.0124 | 0.0138 | -2.25 |
| `1920x1080_bundled400k_softhdr_angular` | 0.42526 | 0.42497 | +0.07 | +2.1 | -0.81 | 0.0124 | 0.0136 | -1.53 |
| `2560x1440_proc50k_classic_legacy` | 0.04395 | 0.04512 | -2.66 | -2.9 | +0.33 | 0.0099 | 0.0109 | -3.30 |
| `2560x1440_proc50k_classic_angular` | 0.04032 | 0.04147 | -2.85 | -4.2 | +0.86 | 0.0100 | 0.0102 | -0.82 |
| `2560x1440_proc50k_softhdr_legacy` | 0.03924 | 0.04092 | -4.29 | -2.0 | +1.63 | 0.0119 | 0.0125 | +0.39 |
| `2560x1440_proc50k_softhdr_angular` | 0.03911 | 0.04104 | -4.92 | -2.5 | +1.38 | 0.0119 | 0.0129 | -1.34 |
| `2560x1440_proc500k_classic_legacy` | 0.52983 | 0.52901 | +0.16 | +3.5 | +0.00 | 0.0106 | 0.0113 | -2.53 |
| `2560x1440_proc500k_classic_angular` | 0.52983 | 0.56032 | -5.75 | -1.0 | -5.66 | 0.0105 | 0.0127 | -13.84 |
| `2560x1440_proc500k_softhdr_legacy` | 0.52976 | 0.52896 | +0.15 | +1.5 | -0.71 | 0.0127 | 0.0137 | -2.58 |
| `2560x1440_proc500k_softhdr_angular` | 0.52982 | 0.52890 | +0.17 | +1.5 | -0.81 | 0.0124 | 0.0146 | -2.88 |
| `2560x1440_bundled400k_classic_legacy` | 0.42057 | 0.42077 | -0.05 | -1.1 | -0.59 | 0.0101 | 0.0116 | -2.80 |
| `2560x1440_bundled400k_classic_angular` | 0.42068 | 0.42055 | +0.03 | +0.4 | +0.24 | 0.0100 | 0.0110 | -2.06 |
| `2560x1440_bundled400k_softhdr_legacy` | 0.42040 | 0.42032 | +0.02 | +0.1 | +0.17 | 0.0124 | 0.0139 | -1.61 |
| `2560x1440_bundled400k_softhdr_angular` | 0.42027 | 0.44984 | -7.04 | -1.0 | -5.82 | 0.0121 | 0.0135 | -13.52 |
| `3840x2160_proc50k_classic_legacy` | 0.04179 | 0.04175 | +0.08 | +0.7 | +0.87 | 0.0098 | 0.0109 | -2.54 |
| `3840x2160_proc50k_classic_angular` | 0.04182 | 0.04178 | +0.09 | +1.5 | +0.96 | 0.0098 | 0.0136 | -0.46 |
| `3840x2160_proc50k_softhdr_legacy` | 0.04184 | 0.04175 | +0.21 | +5.2 | +2.20 | 0.0122 | 0.0138 | +0.36 |
| `3840x2160_proc50k_softhdr_angular` | 0.04181 | 0.04181 | +0.02 | +0.2 | +1.55 | 0.0126 | 0.0140 | +0.30 |
| `3840x2160_proc500k_classic_legacy` | 0.52992 | 0.52938 | +0.10 | +6.6 | +0.12 | 0.0110 | 0.0109 | -0.36 |
| `3840x2160_proc500k_classic_angular` | 0.52992 | 0.57765 | -9.01 | -1.0 | -9.14 | 0.0105 | 0.0107 | -19.32 |
| `3840x2160_proc500k_softhdr_legacy` | 0.52990 | 0.52956 | +0.06 | +1.0 | -0.66 | 0.0128 | 0.0125 | -1.30 |
| `3840x2160_proc500k_softhdr_angular` | 0.52990 | 0.52937 | +0.10 | +9.5 | -0.67 | 0.0127 | 0.0137 | -1.72 |
| `3840x2160_bundled400k_classic_legacy` | 0.42110 | 0.42067 | +0.10 | +22.7 | +0.31 | 0.0100 | 0.0106 | -0.52 |
| `3840x2160_bundled400k_classic_angular` | 0.42117 | 0.42072 | +0.11 | +8.7 | +0.41 | 0.0103 | 0.0099 | -0.01 |
| `3840x2160_bundled400k_softhdr_legacy` | 0.42115 | 0.42067 | +0.11 | +6.9 | +0.77 | 0.0123 | 0.0123 | +0.20 |
| `3840x2160_bundled400k_softhdr_angular` | 0.42124 | 0.42070 | +0.13 | +21.3 | +0.69 | 0.0125 | 0.0126 | -0.05 |

#### Pixel Comparison vs E2 Same-Driver Baseline (AMD & WARP) and Visual Inspection

- **AMD vs retained E2 AMD pixels**: `28/36` bit-identical (`Classic` `14/18`, `SoftHdr` `14/18`), `allBitIdentical=False`, `worstMaxAbsDiffByte = 1` (`1/255`), `worstMeanAbsDiffByte = 1.607510288e-07`, `worstRmsByte = 0.000400938`. Total changed RGB channel samples across all 36 frames = **`8`** (`8` samples total out of ~`1.4` billion), signed diff histogram `{'-1': 4, '1': 4}` (balanced ±1 LSB). Max changed pixels in any single scenario = **`1`** (1 pixel). The 8 differing scenarios are exclusively `proc500k` at 1080p and 1440p (`classic_legacy`, `classic_angular`, `softhdr_legacy`, `softhdr_angular`), each differing by exactly **1 RGB sample** of `±1` byte (`meanAbsDiffByte` `1.61e-7` at 1080p and `9.04e-8` at 1440p).
- **WARP vs retained E2 WARP pixels**: `30/36` bit-identical (`Classic` `15/18`, `SoftHdr` `15/18`), `worstMaxAbsDiffByte = 1` (`1/255`), `worstMeanAbsDiffByte = 1.808449074e-07`, `worstRmsByte = 0.000425259`. Total changed RGB channel samples = **`10`**, signed histogram `{'-1': 10}`. Max changed pixels in any single scenario = **`2`** (max changed pixel fraction `5.43e-7`). Differing 6 scenarios: `2560x1440_proc500k_{classic_legacy,classic_angular,softhdr_legacy,softhdr_angular}` (`2` RGB samples each, `meanAbsDiffByte 1.81e-7`, `rmsByte 0.000425`) and `3840x2160_bundled400k_{classic_angular,softhdr_angular}` (`1` RGB sample each). Full per-scenario metrics in `e5_pixel_details.json`; official compare JSONs `variant/pixel_comparison_amd_vs_e2.json` and `variant/pixel_comparison_warp_vs_e2.json`. Cross-process repeat raw RGBA `36/36` identical.
- Arithmetic/precision explanation: baseline computes `pow(10.0f, -0.4f * star.ApparentMagnitude)` in HLSL (fxc lowers `pow` to float `log2`/multiply/`exp2` or `pow` instruction sequence on the GPU/SIMD math pipe), whereas E5 computes `std::pow(10.0F, -0.4F * star.ApparentMagnitude)` via CRT `powf` on CPU once at upload. CRT `powf` and GPU/FXC `pow` round slightly differently (~1 float32 ULP in `flux` for certain magnitudes). Everything downstream (`flux * exp2(Exposure)`, multiply by `Color`, additive splat accumulation, tonemapping/sRGB) is unchanged and in identical order. Because the relative flux difference is ~`1e-7` relative, almost all pixels quantize identically; only where a pixel's final 8-bit sRGB value lands exactly on a rounding boundary (a handful of bright `500k` star edge/tail pixels) does the output flip by `1` byte (`1/255`). All differences are `1/255` max, alpha diff `0`, visually imperceptible and non-systematic.
- Visual inspection via `ReadMediaFile` of representative 1440p images:
  - `experiments/e2/variant/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B) vs `experiments/e5/variant/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B) — visually identical starfield/bloom (differs by 1 RGB channel sample of ±1 byte out of 11,059,200).
  - `experiments/e2/variant/hardware/pixels/2560x1440_bundled400k_classic_angular.png` (`120,365` B) vs `experiments/e5/variant/hardware/pixels/2560x1440_bundled400k_classic_angular.png` (`120,365` B) — byte-identical PNGs (`bitIdentical=True`). No visual regression.

#### Final Preservation, Cleanup, and Retained Evidence Paths

- Production source state after revert: `git diff --name-only` = `[]` before `PROGRESS_LOG.md` update (`CMakeLists.txt` diff `''`). `HEAD` = `fb426a4128645237cc069494b253dbbdb3befb50` (no commits/pushes). `GATES.md` sha256 `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` unchanged. Real APPDATA exact (`appDataMismatches` = `0`, full `TheStars` APPDATA listing exact `True` — only `session.json` and `settings.json` with exact sha/size/`mtime_ns`); `Documents/TheStars` absent (`exists=False`). All `4871` protected files (E0 baseline, E1–E4 experiment evidence, prior `build/` dirs, `GATES.md`) verified `0` sha256/size/`mtime_ns` mismatches after cleanup. CTest side effects on `build/c28-real-export` (`7` files: 6 PNGs sha/size/mtime + recipe mtime) restored by running baseline `build/windows-msvc/tests/Release/ExportTests.exe` (`rc=0`) plus `os.utime` mtime restoration (`7` mtimes restored). Manifest `build/e5_baseline_manifest_tmp.json` deleted after final `0`-mismatch check.
- Cleanup: `work/` contains ONLY `build` (isolated build tree rebuilt at clean baseline `fb426a4` for any future E6 baseline). Removed `36` temporary entries from `work/` (raw capture dirs, install prefix, consumer dirs, smoke dirs, isolated APPDATA/CWD dirs, logs/scratch JSONs, harness source). Removed `3` `__pycache__` dirs under `tools/` and `tests/` (verified `0` `__pycache__` remaining repo-wide) and temporary `build/_recover_*` / `build/e5_*_tmp.py` scripts.

Retained E5 evidence under `build/optimization-ab/experiments/e5/` (`173` files, `34,655,380` bytes = `34.655` MB):
- `experiments/e5/adjacent_checks.json` — `886` bytes
- `experiments/e5/cleanup_and_preservation.json` — `1,542` bytes
- `experiments/e5/e5_ab_analysis.json` — `89,701` bytes
- `experiments/e5/e5_candidate_files.json` — `784` bytes
- `experiments/e5/e5_pixel_details.json` — `22,305` bytes
- `experiments/e5/e5_runs_and_tests.json` — `26,180` bytes
- `experiments/e5/post_revert_verification.json` — `13,073` bytes
- `experiments/e5/upload_measurements.json` — `12,883` bytes
- `variant/` — AMD `hardware/repeat_{1,2,3}/` (`benchmark_report.{json,md}`, `benchmark_summary.csv`, `environment.json`), `hardware/pixels/` (36 `.png` + 36 `.rgba.zlib` + `pixel_manifest.json`), `warp/timing/` (4 report files), `warp/pixels/` (36 `.png` + 36 `.rgba.zlib` + `pixel_manifest.json`), `noise_summary.json`, `pixel_comparison_amd_vs_e2.json`, `pixel_comparison_warp_vs_e2.json`.

### E6 Experiment — Rate-Limited Visible Count — Raw Evidence and ACCEPT Verdict (2026-12-26)

- Baseline commit: `68c468b1c9552da16d45b1d2517910a27c088094` (accepted E2 runtime plus experiment log commits through E5; E3–E5 reverted). Verified clean `HEAD` = `68c468b...` at start and still unchanged after E6. `GATES.md` untouched (`834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`). No commits/pushes. E7 not begun.

**Verdict: ACCEPT** — retained **uncommitted** in the working tree per instruction ("Do not commit/push"; parent handles commit per G5). Grounds: (1) Large, repeatable moving-camera CPU improvement far beyond noise on 50k/400k/500k at 1440p: `Render` CPU wall mean drops `2.1224 -> 0.0132 ms` (**`+99.38%` gain**, 50k), `16.8141 -> 0.0667 ms` (**`+99.60%`**, 400k), `21.2299 -> 0.0955 ms` (**`+99.55%`**, 500k), including periodic refresh cost in the means; 6-block ranges do not overlap. Frame cadence interval mean improves `84.85%` / `95.09%` / `95.43%` in the bounded offscreen loop. (2) Visible-count recomputation rate drops from `340.38 / 53.37 / 42.55` updates/s to `3.75 / 3.61 / 3.75` updates/s (matching ~4 Hz / 250 ms policy). (3) Statistics semantics explicit and correct: `VisibleCountValid` distinguishes fresh vs reused counts without touching `CountsValid`/`CatalogStarCount`; first/discrete changes and `ResetStatistics` always produce valid counts; export suppresses internal count work and preserves statistics; benchmark records only fresh counts. (4) Pixels and D3D11 state unchanged: 36-scenario AMD and WARP benchmark pixels `36/36` bit-identical vs E2; rate-limited moving-camera harness rendered pixels bit-identical to default policy on all 3 catalogs with settled counts matching exactly; static GPU `StarSplat` mean gain `+0.10%` and total GPU `-0.24%` are within noise (no GPU pipeline change). (5) Full CTest `38/38` Debug & Release, focused `12/12`, external consumer and generator smoke pass.

#### Implementation and Public Semantics (Candidate Retained Uncommitted)

- Public additions (source-compatible: added methods on `D3D11Renderer`, added trailing-initialized field in `RenderStatistics`, no removed/changed signatures): `Result<None> SetMinimumVisibleCountRefreshInterval(double intervalMs)` and `double GetMinimumVisibleCountRefreshInterval() const noexcept` on `D3D11Renderer` (`include/TheStars/D3D11/D3D11Renderer.h`), and `bool VisibleCountValid = false` after `CountsValid` on `RenderStatistics` (`include/TheStars/Core/RenderStatistics.h:42`). `operator==` remains defaulted and compares all fields.
- Validation: `intervalMs` must be `std::isfinite` and `>= 0.0`; negative, `-inf`, `+inf`, `NaN` return `ErrorCode::InvalidInput` with `Field = "minimumVisibleCountRefreshIntervalMs"` and leave policy and all state unchanged. `-0.0` equals `0.0`. Changing to a different valid interval sets `VisibleCountDirty = true` and `Statistics.VisibleCountValid = false` so next `Render` refreshes immediately.
- `Render` visible-count block: default `0.0` runs the exact pre-E6 condition (`VisibleCountDirty` or camera/settings/target size changed) and `ProjectStar` loop and sets `VisibleCountValid = true` (`CountsValid = true` and `CatalogStarCount = CatalogCount` unchanged). With `intervalMs > 0` (and `!SuppressVisibleCount`): `nonCameraChange` (dirty / `RenderSettings` inequality / target width or height change) or `!HasVisibleCountRefresh` recomputes immediately and stamps `LastVisibleCountRefresh` from one `std::chrono::steady_clock::now()` sample; otherwise camera-only change recomputes iff `elapsedMs >= intervalMs`, else reuses `CachedVisibleCount` with `VisibleCountValid = false` and does **not** overwrite `LastCountCamera` (so pending motion remains tracked and subsequent interval checks compare against the last computed pose). Unchanged camera relative to `LastCountCamera` uses the already-exact cache with `VisibleCountValid = true` without recomputing. No heap allocation in any path.
- `SetCatalog` and `ResizeTarget` (both early same-size path and reallocating path) set `VisibleCountDirty = true` and `Statistics.VisibleCountValid = false`. `ResetStatistics()` resets `Statistics` to `RenderStatistics{}` and sets `VisibleCountDirty = true`, `HasVisibleCountRefresh = false` so next `Render` forces a fresh valid count regardless of interval.
- `RenderCubemapFace`: sets `SuppressVisibleCount = true` via RAII guard (alongside `SuppressTiming`) so internal `Render` calls skip CPU visible-count computation entirely, and extends its existing viewport `ScopeExitGuard` to save/restore `LastVisibleCountRefresh` and `HasVisibleCountRefresh` in addition to existing `VisibleCountDirty`/`CachedVisibleCount`/`LastCount*`/`Statistics` fields. Result: face pixels are bit-identical to default policy and external `GetStatistics()` and refresh timer state are untouched.
- Generator policy: `src/Composition.cpp` after `D3D11Renderer::Create` calls `SetMinimumVisibleCountRefreshInterval(250.0)` (`kGeneratorVisibleCountRefreshIntervalMs = 250.0`, checked result, startup fails cleanly on error). Performance UI (`ImGuiGeneratorView.cpp` `DrawPerformanceTab`) draws `performance.visibleStars` only when `stats.CountsValid && stats.VisibleCountValid` (row hidden while stale; string ID literal retained so Section 7 string inventory and `UiContractTests` unchanged, `0` new strings). Benchmark: `BenchmarkRunner` default every-change renderers and `if (snap.CountsValid && snap.VisibleCountValid)` when sampling counts, so scenario `VisibleStarCount` never comes from an interval-reused snapshot.
- Docs updated: `CHANGELOG.md` (`Unreleased`), `docs/INTEGRATION.md`, `docs/GENERATOR.md` (Performance row 2 and Reset Statistics behavior), `docs/PERFORMANCE.md` (`RenderStatistics` fields and policy summary, line ref `RenderStatistics.h:24-53`). `test_doc_audit.py` passes `9/9` (Section 7 `used-runtime-id` count unchanged at `160`).
- Candidate file SHA-256 (`e6_candidate_files.json`; all 14 files still match on disk uncommitted):
- `CHANGELOG.md` -> `d339dd1d2899ee9da22972c823ec625189ee95449058960a262191fde0cb572c`
- `docs/GENERATOR.md` -> `fb59a82c96850cdcb05902ec5b329f95e5387d7b1198e8dd6bc1a6eaaf5e1ac8`
- `docs/INTEGRATION.md` -> `47ffc881171946ff5caed680763f09e8e6a446e6eb5b8d08fa7881263f1fbff9`
- `docs/PERFORMANCE.md` -> `3f020247b10e735410d25d32f258a3f9f80a3688515cc89d394e69f36b192a30`
- `include/TheStars/Core/RenderStatistics.h` -> `d2a497d2573f461aeb81a61345f1ca1fddc5f150c8f18143f2c1d74f7f41c9a0`
- `include/TheStars/D3D11/D3D11Renderer.h` -> `c18de2a6cdec10898a3fe22bf4ed8b7ddda5f3a53f1fa8ee31b9dc005317806e`
- `src/Application/Performance/BenchmarkRunner.cpp` -> `ccb9855c5103524c9e91e2b91534c8df67359132215fb1758a34b655443937e6`
- `src/Composition.cpp` -> `b45b16aa5360abb38809ee13ea8bdd6a3149ef5fa717398c9a757bf3540b86c3`
- `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` -> `e7d61deb2a2c39fc9821e5f120b8f5b1a5ff89f0f1142acd769103e809ee8e83`
- `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` -> `7544af1ae306b455ad8711f4edb006225a981ce367e1e8d62986824a7cc52d22`
- `tests/Application.Tests/BenchmarkRunnerTests.cpp` -> `dc1545bbcef006b1a9cb624f9e7cb8de8ca084c7a7935f53bf5e61164ffc5828`
- `tests/Infrastructure.Tests/D3D11NativeSafetyTests.cpp` -> `84a26ef249cf08032685a1ca823b6603ba1f8ecd05f8650dba07c1502a1c33d0`
- `tests/Infrastructure.Tests/D3D11RendererTests.cpp` -> `c7a4dce966d7a5a9b26aa4783892dc76c23b3d014ebed96087bfbf50d1868cd0`
- `tests/Infrastructure.Tests/GeneratorViewTests.cpp` -> `c02525ca438d596ed0b1bca3cedbb7d1d3ec35eb08a603b5c7026857b175b077`

#### Deterministic Tests Added

- `D3D11RendererTests` (`TestVisibleCountRefreshPolicy`, run on WARP device): default `0` getter and every-change camera counts (`2` vs `0` forward/side); invalid intervals (`-1.0`, `-0.0001`, `NaN`, `+inf`, `-inf`) rejected with `InvalidInput` field `minimumVisibleCountRefreshIntervalMs` and no state change both at `0` and at `200 ms`; `SetCatalog`/`ResizeTarget` mark `VisibleCountValid=false` before Render and produce fresh valid counts within interval; camera-only changes within `200 ms` reuse cached count (`VisibleStarCount` stays `1`, `VisibleCountValid=false`, `CountsValid=true`, `CatalogStarCount` unchanged) across repeated camera flips; returning to last counted camera is immediately valid; `RenderSettings` change within interval forces fresh count; `25 ms` interval after `60 ms` monotonic sleeps refreshes counts (`1 -> 0 -> 1`); `ResetStatistics()` equals `RenderStatistics{}` and next immediate Render produces fresh count `0` for moved camera despite `200 ms` interval; resetting interval to `0` resolves stale count on next Render without further camera change; zero `operator new` allocations (`TAllocationCount`) and 200/200 stale reuse frames across 200 moving-camera `Render`+`GetStatistics` calls; export suppression (exact `GetStatistics()` equality before/after `RenderCubemapFace` under both default `0` and `2000 ms` stale state, bit-identical cubemap face pixels between policies, post-export render still stale within original interval proving timer/cache not touched); bit-identical 1440p-equivalent viewport RGBA pixels under stale rate-limit vs default policy; full `StateSnapshot` D3D11 state restoration equality.
- `D3D11NativeSafetyTests` L03: added 200-frame rate-limited camera-motion `Render` loop with allocation tracking (`rateLimitedRenderAllocations = 0`, `staleFrames = 200`) into existing zero-allocation check without changing row count.
- `GeneratorViewTests`: valid path (`CountsValid=true`, `VisibleCountValid=true`) plus explicit draw passes with stale (`CountsValid=true, VisibleCountValid=false`) and invalid (`CountsValid=false, VisibleCountValid=false`) statistics across Performance tab (valid viewport/draw data, zero unintended actions).
- `BenchmarkRunnerTests`: mock `MakeGpuStats` sets `VisibleCountValid = true`; new case with 4 `CountsValid=true, VisibleCountValid=false` snapshots (`VisibleStarCount = 999` stale sentinel) verifies benchmark result keeps `CountsValid=false` and `VisibleStarCount=0` (never records stale count).
- Test-authoring note: initial version of new renderer test called `RenderCubemapFace` with face size `128` (unsupported; valid set is `256..4096`) causing 3 assertion failures on first focused run; fixed test-only face size to `256` (production code unchanged) and re-ran all suites cleanly below.

#### Moving-Camera Render CPU Time, Frame Cadence, and Visible-Count Update Rate (1440p, 50k/400k/500k)

- Method: Temporary C++ harness MovingCameraMeasure (source retained in moving_camera_measure.cpp) linked against isolated candidate work/build Release libs; hardware D3D11 device, D3D11Renderer default RenderSettings{} (SoftHdr, Legacy 0.5 px, ACES, sRGB, Exposure 3.0), ResizeTarget(2560,1440), caller-owned R8G8B8A8 RTV, GPU timing enabled (default). Camera yaw advances 0.0025 rad per frame continuously so camera changes every frame. Offscreen loop with 2-in-flight-frame D3D11_QUERY_EVENT ring pacing outside the Render CPU timer (bounds GPU backlog; avoids driver queue saturation stalls). Per block: 0.25 s moving warmup then fixed 1.2 s measured window; policies interleaved per catalog per process in order [0, 250, 0, 250] ms; 3 independent process runs -> 6 blocks per policy per catalog (>= 300 total every-change frames and thousands of rate-limited frames per catalog). Render CPU time = steady_clock around renderer->Render only; frame cadence from consecutive Render start timestamps and window span; visibleCountUpdatesPerSec = count of measured frames with GetStatistics().VisibleCountValid==true divided by measured window seconds (valid because camera changes every frame and default 0 policy had freshValidFrames == measuredFrames on all blocks). Isolated APPDATA/CWD per process run (0 files created). Temporary CMake target and exe removed and clean Release/Debug rebuilt afterwards.
- Pilot harness notes (superseded, recorded for transparency): an initial unpaced offscreen fixed-200-frame loop let rate-limited frames complete in ~2.3 ms total (<250 ms interval, 0 updates inside measured window and ~50k CPU submits/s) and saturated the unbounded D3D11 command queue, causing a single `Render` to stall `15.38 s` (`windowSeconds` `15.56` on one 400k block and process timeout on another run). Adding the 2-in-flight query ring and switching to fixed 1.2 s time windows eliminated stalls (`windowSeconds` ~`1.2` on all retained blocks). Offscreen cadence below is non-present offscreen throughput (no vsync `Present`), not display FPS; on a vsync display `Render` CPU savings is what relieves the 60 Hz budget (every-change CPU pass alone is `16.8–21.2 ms` on 400k/500k vs `16.7 ms` 60 Hz budget).

| Catalog | Policy | Blocks | Render CPU mean ms (block-mean min..max) | Render median ms | p95 ms | p99 ms | Frame interval mean / median ms | Loop FPS mean | Fresh valid fraction | Visible-count updates/s (min..max) |
|---|---:|---:|---|---:|---:|---:|---|---:|---:|---|
| `proc50k` | 0 ms | 6 | 2.1224 (2.1022..2.1635) | 2.0884 | 2.3076 | 2.7545 | 2.9389 / 3.4036 | 340.4 | 1.00000 | 340.38 (334.14..344.13) |
| `proc50k` | 250 ms | 6 | 0.0132 (0.0124..0.0145) | 0.0090 | 0.0160 | 0.0207 | 0.4451 / 0.5301 | 2248.1 | 0.00167 | 3.75 (3.33..4.17) |
| `bundled400k` | 0 ms | 6 | 16.8141 (16.6954..17.0115) | 16.6564 | 17.8310 | 18.3353 | 18.7450 / 20.1076 | 53.4 | 1.00000 | 53.37 (52.80..53.80) |
| `bundled400k` | 250 ms | 6 | 0.0667 (0.0613..0.0768) | 0.0092 | 0.0183 | 0.0250 | 0.9203 / 0.9097 | 1086.8 | 0.00332 | 3.61 (3.33..4.17) |
| `proc500k` | 0 ms | 6 | 21.2299 (21.0620..21.3777) | 21.0495 | 22.3895 | 23.3318 | 23.4640 / 24.2625 | 42.5 | 1.00000 | 42.55 (42.30..42.88) |
| `proc500k` | 250 ms | 6 | 0.0955 (0.0837..0.1079) | 0.0092 | 0.0189 | 0.0270 | 1.0733 / 1.0145 | 931.2 | 0.00403 | 3.75 (3.33..4.17) |

| Catalog | Render CPU mean Δ ms | Render CPU mean gain % | Render median gain % | Interval mean gain % | Interval median gain % | Updates/s ratio 250/0 | Updates/s reduction % |
|---|---:|---:|---:|---:|---:|---:|---:|
| `proc50k` | -2.1091 | +99.376 | +99.570 | +84.854 | +84.426 | 0.0110 | 98.90 |
| `bundled400k` | -16.7474 | +99.603 | +99.945 | +95.090 | +95.476 | 0.0676 | 93.24 |
| `proc500k` | -21.1344 | +99.550 | +99.956 | +95.426 | +95.819 | 0.0881 | 91.19 |

- Explanation: every-change CPU visible-count loop (`RotateDirection` + `ProjectStar` over all catalog stars on CPU at end of `Render`) costs `~2.1 ms` per moving frame at 50k, `~16.8 ms` at 400k, `~21.2 ms` at 500k — `2–21 ms` of pure CPU work on every camera-moving frame. With 250 ms policy, that loop runs only `~3.6–3.75` times/s (`0.17%–0.40%` of measured frames, so `VisibleStarCount` numeric value changes on `~4.3–4.5` refreshes per 1.2 s window rather than on every frame; mean `Render` CPU includes those refresh spikes). Median `Render` CPU drops to `~0.009 ms` (pure GPU submit path with no culling loop).
- Coherence measured in harness on all 3 catalogs across all 3 process runs (9/9 checks): `staleDuringRateLimitedRender = true` (confirmed stale reuse path exercised), `pixelIdenticalVsDefault = true` (full 2560x1440 RGBA8 readback byte-identical between stale rate-limited render and default-policy render at identical camera pose), `settledCountMatches = true` (after 300 ms idle/interval expiry, fresh `VisibleStarCount` equals exact every-change count at final pose — e.g. values per run recorded in `e6_moving_camera_ab.json`), and `invalidCountsFlagFrames = 0` on every block (`CountsValid` always true after successful Render). Raw per-block JSONs preserved in `move_measure_run1..3.json` and consolidated in `e6_moving_camera_ab.json`; harness source in `moving_camera_measure.cpp`.

#### Static GPU Pipeline A/B and Same-Driver Pixel Verification vs E2 Baseline

- Static 36-scenario AMD runs use benchmark default policy (`0`, every-change):
`hw_e6_1` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver hardware --warmup 20 --frames 120 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e6_raw\hw_repeat_1 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\hardware\repeat_1
```

`hw_e6_2` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver hardware --warmup 20 --frames 120 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e6_raw\hw_repeat_2 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\hardware\repeat_2
```

`hw_e6_3` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver hardware --warmup 20 --frames 120 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e6_raw\hw_repeat_3 --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\hardware\repeat_3
```

`warp_e6` command:
```bash
C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\build\Release\TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms classic,softhdr --sizes legacy,angular --budget-ms 30000 --driver warp --warmup 2 --frames 4 --capture-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\work\e6_raw\warp --output-dir C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\warp\timing
```

| Run | rc | Wall (s) | `complete` / `referenceGrade` | Stdout | APPDATA / CWD files |
|---|---:|---:|---|---|---|
| `hw_e6_1` | 0 | 10.76 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\hardware\repeat_1` | 0/0 |
| `hw_e6_2` | 0 | 10.73 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\hardware\repeat_2` | 0/0 |
| `hw_e6_3` | 0 | 10.73 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\hardware\repeat_3` | 0/0 |
| `warp_e6` | 0 | 70.69 | True / False | `TheStarsBenchmark complete: mode=custom scenarios=36/36 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e6\variant\warp\timing` | 0/0 |

- Static GPU vs retained E2 AMD 3-repeat baseline: `StarSplat` pass gainPct mean/median/min/max = `[0.0969, 0.034, -1.3193, 1.3849]` (mean base `0.332316` ms vs variant `0.332216` ms; Classic mean `+0.0614%`, SoftHdr mean `+0.1324%`; `gainOverSe` mean/median `[2.1954, 1.6632]` driven by tiny ~0.0001 ms differences against ~0.0001 ms SE on noisy scenarios). Total `gpuTotalMs` gainPct mean/median/min/max = `[-0.2363, -0.2586, -1.204, 1.4772]` (base `0.51983` ms vs variant `0.521309` ms — sub-`0.002 ms` noise, no GPU pipeline timing change beyond noise). `cpuSubmit` mean `+4.77%` of tiny ~0.011 ms timer noise; frame interval mean `+1.05%`. Cross-repeat raw RGBA SHA identity `36/36` and `36/36`.
- **Pixels vs E2 same-driver**: AMD `36/36` bit-identical (`allBitIdentical=True`, max/mean/RMS all `0`), WARP `36/36` bit-identical (`max/mean/RMS` all `0`) — default policy preserves exact pixels on hardware and WARP. JSONs: `variant/pixel_comparison_amd_vs_e2.json`, `variant/pixel_comparison_warp_vs_e2.json`. Generator 250 ms policy pixel equality additionally proven by bit-identical 1440p moving-camera harness readbacks, bit-identical cubemap face outputs in unit tests, and passing generator smoke export/restore parity metrics.
- D3D11 state unchanged: `D3D11StateTests` passed, explicit `StateSnapshot` before/after `StatesMatch` assertion in new rate-limit test passed, `D3D11NativeSafetyTests` COM ref/zero-alloc checks passed.
- Visual inspection via `ReadMediaFile` of retained 1440p images:
  - E6 AMD `variant/hardware/pixels/2560x1440_proc500k_softhdr_legacy.png` (`460,825` B): identical image hash/bytes to E2 (`bitIdentical=True`), clean star points and SoftHdr bloom.
  - E6 AMD `variant/hardware/pixels/2560x1440_bundled400k_classic_angular.png` (`120,365` B): identical bytes to E2.
  - E6 WARP `variant/warp/pixels/2560x1440_proc50k_softhdr_angular.png` (`78,886` B): clean starfield, `bitIdentical=True` vs E2 WARP. All visually indistinguishable from E2 baseline.

#### Builds, Focused/Full CTest, Consumer, Smoke on Candidate (Before and Retained After ACCEPT)

- Candidate builds: full Release `rc=0` wall `25.28s` (`warning C` = `0`), Debug `rc=0` wall `17.98s` (`warning C` = `0`); clean rebuilds after removing temporary harness CMake target/exe: Release `rc=0` wall `2.74s` (`warning C` = `0`), Debug `rc=0` wall `1.96s` (`warning C` = `0`).
- Focused CTest 12 suites (GpuTimer/Renderer/State/NativeSafety/Resource/Cubemap/GeneratorView/UiContract/BenchmarkRunner/Export/`Generator.ShellSmoke`/`Generator.Version`): Release `12/12` PASS (`rc=0`, wall `30.03s`, CTest `30.00 sec`), Debug `12/12` PASS (`rc=0`, wall `77.5s`, CTest `77.47 sec`). Full CTest on candidate: Debug `38/38` PASS (`rc=0`, wall `200.69s`, CTest `Total Test time (real) = 200.66 sec`), Release `38/38` PASS (`rc=0`, wall `89.96s`, CTest `Total Test time (real) =  89.93 sec`). `test_doc_audit.py` `rc=0` (`Ran 9 tests ... OK`, 9/9).
- Adjacent checks on candidate install prefix (`adjacent_checks.json`): install `rc=0` (`0.43s`); external `find_package` consumer cfg/build/run `rc=[0, 0, 0]` (walls `[2.54, 3.98, 0.28]` s), exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, consumer CWD files `[]`; installed `--version` `rc=0` stdout `'TheStars Generator 0.1.0\n'`; installed `--smoke` `rc=0` exact stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`; uses installed `RealSky.bin` = `True`; isolated APPDATA files = `0`; smoke parity/upload metrics `{"rotationFrameUploadsAdded": 0, "tempExportUploads": 1, "exportRestoreUploads": 1, "requestedMismatchBytes": 0, "bakedMismatchBytes": 122278, "rendererRestoredBitExact": 1, "postExportFrameWithoutReupload": 1}` (`rendererRestoredBitExact=1`, `requestedMismatchBytes=0`, `rotationFrameUploadsAdded=0`, `postExportFrameWithoutReupload=1` — generator 250 ms policy preserves all export/restore/rotation parity and zero re-upload guarantees).

#### Final Preservation, Cleanup, and Retained Evidence Paths

- Accepted source state: all 14 candidate files retained uncommitted in working tree with exact recorded SHA-256 (`candidateSourceShaMismatches` = `[]`), `CMakeLists.txt` diff `''`, `HEAD` = `68c468b1c9552da16d45b1d2517910a27c088094` (no commits/pushes). `GATES.md` sha256 `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` unchanged. Real APPDATA exact (`appDataMismatches` = `0`, directory listing exact `True`); `Documents/TheStars` absent (`exists=False`). All `5044` protected files verified `0` sha256/size/`mtime_ns` mismatches after cleanup. CTest side effects on `build/c28-real-export` restored via baseline `build/windows-msvc/tests/Release/ExportTests.exe` (`rc=0`) + `os.utime` (`7` mtimes restored). Manifest `build/e6_baseline_manifest_tmp.json` deleted after final `0`-mismatch check.
- Cleanup: `work/` contains ONLY `build` (isolated build tree containing accepted E6 candidate Release & Debug binaries). Removed `35` temporary entries from `work/` (raw benchmark captures, install prefix, consumer dirs, smoke dirs, isolated APPDATA/CWD dirs, harness binary build artifacts — harness source and results retained in `experiments/e6/`, logs and scratch JSONs after transcription). Temporary CMake target removed (`MovingCameraMeasure` target and exe deleted). Removed `3` `__pycache__` dirs under `tools/` and `tests/` (`0` `__pycache__` remaining) and temporary `build/e6_*_tmp.py` scripts.

Retained E6 evidence under `build/optimization-ab/experiments/e6/` (`178` files, `34,687,630` bytes = `34.688` MB):
- `experiments/e6/adjacent_checks.json` — `1,011` bytes
- `experiments/e6/candidate_ctest_results.json` — `13,995` bytes
- `experiments/e6/cleanup_and_preservation.json` — `1,063` bytes
- `experiments/e6/e6_candidate_files.json` — `1,762` bytes
- `experiments/e6/e6_moving_camera_ab.json` — `37,859` bytes
- `experiments/e6/e6_runs_and_tests.json` — `29,458` bytes
- `experiments/e6/e6_static_gpu_ab.json` — `77,793` bytes
- `experiments/e6/move_measure_runs_meta.json` — `1,118` bytes
- `experiments/e6/move_measure_run1.json` — `5,910` bytes
- `experiments/e6/move_measure_run2.json` — `5,910` bytes
- `experiments/e6/move_measure_run3.json` — `5,910` bytes
- `experiments/e6/move_measure_summary.json` — `6,041` bytes
- `experiments/e6/moving_camera_measure.cpp` — `13,362` bytes
- `variant/` — AMD `hardware/repeat_{1,2,3}/` reports, `hardware/pixels/` (36 PNG + 36 `.rgba.zlib` + manifest), `warp/timing/` reports, `warp/pixels/` bundle, `noise_summary.json`, `pixel_comparison_amd_vs_e2.json`, `pixel_comparison_warp_vs_e2.json`.

### E7 Experiment — Zero-Intensity Soft HDR Fast Path — Raw Evidence and ACCEPT Verdict (2026-12-26)

- Baseline commit: `c5de62f63c5d06873737528d0eadeba3369601b3` (accepted E1/E2/E6 committed runtime). `HEAD` unchanged throughout E7 (`c5de62f...`). `GATES.md` untouched (`834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16`). No commits/pushes. Final audit not begun.

**Verdict: ACCEPT** — retained **uncommitted** in the working tree per instruction ("Do not commit/push"; G5 commit/push owner is Parent). Grounds: (1) Zero-intensity Soft HDR total GPU gain is large and far beyond repeat noise on all 18 zero-bloom scenarios (1080p/1440p/4K × 50k/400k/500k × Legacy/Angular): mean `gainPct` **`+29.1291%`**, median `+26.1222%`, min `+11.297%`, max `+58.59%`; `18/18` scenarios gain more than the baseline 3-run max-min spread (`gainPct / baseline repeat relSD` min/median `3.0x` / `80.7x` vs baseline repeat relSD median `0.312%`). Mean total GPU drops `0.5562 -> 0.4157 ms` (`0.1405 ms` avg saved, matching `0.1332 ms` average baseline bloom-pass work skipped). CPU submit gain mean `+18.64%` and frame interval gain mean `+27.04%` (all 18 positive). (2) Exact output: zero-Soft pixels before/after are **bit-identical on both AMD (`18/18`) and WARP (`18/18`)**, and zero-Soft matches Classic star-only with measured float max diff **`0.0`** (`C24SoftIntensityZeroMaxDiff=0`, `E7FreshZeroSoftVsClassicMaxDiff=0`, `E7PreviewZeroSoftVsClassicMaxDiff=0`). (3) Nonzero Soft and Classic unchanged: 36-scenario matrix pixels `36/36` bit-identical on AMD and WARP vs E2 (and hence vs E6 pixels which were `36/36` bit-identical to E2), and nonzero Soft GPU timings within noise (Soft total GPU gain mean `-0.044%` vs E2 and `+0.210%` vs E6). (4) Active pass mask and benchmark `expectedActive` correctly switch to StarSplat + Composite with invalid/`0.0` and zero samples on bloom passes. (5) Focused `12/12` and full CTest `38/38` Debug & Release, external consumer and generator smoke all pass.

#### Implementation (Candidate Retained Uncommitted)

- `D3D11GpuTimer` (`D3D11GpuTimer.h/.cpp`): `BeginFrame(BloomMode, uint64_t, bool softZeroBloom = false)` (optional arg keeps all existing 2-arg callers source-compatible) and private `ActiveMaskForMode(BloomMode, bool softZeroBloom = false)` — when `bloomMode == SoftHdr && softZeroBloom` returns StarSplat|Composite mask (`0x21`, same as Classic); per-slot `ActivePassMask` means cohort query issuance (`RequiredMaskForActiveMask`), polling, and `ApplyToStatistics` naturally issue timestamps only for active passes and mark inactive bloom passes (`BloomPrefilter`, `HorizontalBlur`, `VerticalBlur`) and folded `Upscale` `PassGpuTimeValid=false` / `PassGpuTimeMs=0.0`. Query pool size/ownership unchanged (`LiveQueryObjectCount` still `68` in native safety). Nonzero Soft mask unchanged (`0x2F`), Classic mask unchanged (`0x21`).
- `D3D11Renderer.cpp`: computes `softZeroBloom = (settings.Bloom == BloomMode::SoftHdr && settings.BloomIntensity == 0.0F)`, passes it to `GpuTimer.BeginFrame`, and in the Soft branch wraps prefilter/blur CB Map + draw + pass brackets in `if (!softZeroBloom)` (so 3 skipped CB uploads and 3 skipped fullscreen draws per frame at zero bloom). `SoftComposite` still runs (`compCb` retains `BloomIntensity = 0.0`, `ExtinctionPreview`, `DimmingPreview`, `Tonemapping`, `Output`); `softCompositeSrvs` binds `{hdrSrv, softZeroBloom ? hdrSrv : softTempSrv}` — binding finite `HdrTarget` SRV at `t1` when skipping avoids sampling stale or never-written `SoftTempTarget` (avoids NaN `0*NaN` risk on fresh intermediates) while `BloomTexture * 0.0f` is exact `+0.0`. Nonzero Soft and Classic branches/draws untouched.
- `BenchmarkRunner.cpp`: `ExpectedPassActive(BloomMode bloom, float bloomIntensity, std::size_t passIndex)` — Classic unchanged; Soft returns true for StarSplat/Composite always, for bloom passes (`1,2,3`) only when `bloomIntensity != 0.0F`, false for `Upscale`; called with `(scenario.Bloom, scenario.Settings.BloomIntensity, p)`. Updated `PassSampleDefinition` self-describing JSON string accordingly. `BenchmarkScenario.Settings` already carries intensity — no scenario struct layout change.
- Custom benchmark control (`tools/benchmark/main.cpp`): added custom-only `--bloom-intensity <float>` (finite `[0, 2]` canonical bound, duplicate/missing/non-numeric/`NaN`/out-of-range or use with `--full`/`--smoke` -> exit `2` with `Usage:`). Applies override only to SoftHdr custom scenarios and appends sanitized `_bi<tag>` to Soft scenario IDs (`0` -> `_bi0`, `0.5` -> `_bi0p5`) and label suffix. `mode="custom"`, `referenceGrade=false` (verified in all run reports). `benchmark_io.cpp` already writes `renderSettings.bloomIntensity` and `expectedActive` in reports. Updated `tests/BenchmarkCliSmoke.py` pass expectation helper, invalid-usage cases, and live custom `0` and `0.5` run assertions.
- Docs updated: `CHANGELOG.md`, `README.md` (usage and custom flags), `docs/PERFORMANCE.md` (usage, options table, custom matrix note, `PassGpuTimeMs` row, Soft active passes bullet, `expectedActive` field doc), `docs/INTEGRATION.md` §6.3 SoftHdr bullet, `D3D11Renderer.h` `Render` comment, `D3D11GpuTimer.h` `BeginFrame` comment. `test_doc_audit.py` 9/9 OK.
- Candidate file SHA-256 (14 files, all still matching on disk uncommitted — `e7_candidate_files.json`):
- `CHANGELOG.md` -> `13e53c90e024a8f3f9a21145986cbafd4b65e0c22c591d4ce6f69951b099f13e`
- `README.md` -> `705f357a5cb97ac07848c90e194ec7496ff74c4400ea447fedd4ee3b33ab3410`
- `docs/INTEGRATION.md` -> `f73cc9b34285e442b2b5db040b934d2733eb23fa1efd10657d627066c7d05809`
- `docs/PERFORMANCE.md` -> `0f3344cb6fda16e40d1bd93b503633143bc0a8d57b32c019f69b1cb168b9eff9`
- `include/TheStars/D3D11/D3D11Renderer.h` -> `d5c94eaa82044bfbd8e88512338747c8fd09b7dd42de9a7ee85bd90df694f568`
- `src/Application/Performance/BenchmarkRunner.cpp` -> `701c5f08314806871390cb3f57dfa7fa0a9a498c62ddbbb826c6fdd42287ef83`
- `src/Infrastructure/Rendering/D3D11/D3D11GpuTimer.cpp` -> `dfa4e974fa0ce5005e81f6e28b404aa13d428856a6cc7393bb67cb93debcfc2d`
- `src/Infrastructure/Rendering/D3D11/D3D11GpuTimer.h` -> `53d13929559856aa240b169dee7ed69f9c4948499c756879aa38b405a6439ea6`
- `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` -> `0989bfd2f4c7158ddb6d3d01d3ca87f9668156b3c5e20ea6db4b93a68d7b7c87`
- `tests/Application.Tests/BenchmarkRunnerTests.cpp` -> `0b6bb2f70c9afa87fb7165280ebc6322090d86d9cafeb16f417d28c855a938fb`
- `tests/BenchmarkCliSmoke.py` -> `187c2fd65763dcba3eee74c96762d529c36d9c6abc9398382ec6b394a2165106`
- `tests/Infrastructure.Tests/D3D11GpuTimerTests.cpp` -> `0b3054a4f9b45da352f2eaa11ff9bd5f2d2beded147118e35f981749f917de2a`
- `tests/Infrastructure.Tests/D3D11RendererTests.cpp` -> `2f9ff27372f89436be11aa604490a791d4fed3196354d64a83562650070b7df8`
- `tools/benchmark/main.cpp` -> `ba68e343b8c49b1471bebec2c4914488bb3edcb94ea181ebe0fbe782794319c3`

#### Zero-Intensity Soft HDR A/B Method and Runs

- Baseline was measured on a **CLI-only baseline build** verified by `git diff --name-only == ["tools/benchmark/main.cpp"]` (pipeline, timer, and `BenchmarkRunner` untouched). Baseline reports confirm all 18 zero-bloom Soft scenarios ran **5 active Soft passes** (`passGpu[1].expectedActive == true` and `sampleCount == gpuTotalMs.count == 120`), providing true pre-E7 pass and total timings and baseline bloom pass durations for skipped work. Matrix: `--custom --driver hardware --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --blooms softhdr --sizes legacy,angular --bloom-intensity 0 --warmup 20 --frames 120 --budget-ms 30000` (18 scenarios), 3 AMD process repeats + 1 WARP run (`--driver warp --warmup 2 --frames 4`) for pixels on each side. Per-scenario noise from `benchmark_pixels.py noise` on each 3-repeat set. Candidate zero runs additionally verified in-script `passGpu` StarSplat & Composite `expectedActive/valid == true` and bloom passes + Upscale `expectedActive=false`, `valid=false`, `sampleCount=0` on every scenario.
- Common zero-Soft command template: `build/optimization-ab/work/build/Release/TheStarsBenchmark.exe --custom --resolutions 1920x1080,2560x1440,3840x2160 --catalogs proc50k,bundled400k,proc500k --sizes legacy,angular --budget-ms 30000 --blooms softhdr --bloom-intensity 0 --driver <driver> --warmup <w> --frames <f> --capture-dir <work raw dir> --output-dir <dir>` (full exact argv arrays in `baseline/baseline_zero_soft_runs.json` and `candidate_benchmark_runs.json`; all isolated APPDATA/CWD with 0 files created).

| Run set | Name | rc | Wall (s) | Scenarios | `complete`/`referenceGrade` | Baseline 5-active bloom ran | Stdout summary |
|---|---|---:|---:|---:|---|---|---|
| baseline bi0 | `hw_base_bi0_1` | 0 | 7.95 | 18 | True/False | True | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\baseline\hardware\bi0_repeat_1` |
| baseline bi0 | `hw_base_bi0_2` | 0 | 7.94 | 18 | True/False | True | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\baseline\hardware\bi0_repeat_2` |
| baseline bi0 | `hw_base_bi0_3` | 0 | 7.96 | 18 | True/False | True | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\baseline\hardware\bi0_repeat_3` |
| baseline bi0 | `warp_base_bi0` | 0 | 38.01 | 18 | True/False | True | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\baseline\warp\bi0_timing` |
| candidate bi0 | `hw_var_bi0_1` | 0 | 7.48 | 18 | True/False | False (skipped; 2 active passes) | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\variant_zero\hardware\bi0_repeat_1` |
| candidate bi0 | `hw_var_bi0_2` | 0 | 7.54 | 18 | True/False | False (skipped; 2 active passes) | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\variant_zero\hardware\bi0_repeat_2` |
| candidate bi0 | `hw_var_bi0_3` | 0 | 7.50 | 18 | True/False | False (skipped; 2 active passes) | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\variant_zero\hardware\bi0_repeat_3` |
| candidate bi0 | `warp_var_bi0` | 0 | 20.32 | 18 | True/False | False (skipped; 2 active passes) | `TheStarsBenchmark complete: mode=custom scenarios=18/18 referenceGrade=0 outputDir=C:\Users\Matt\source\repos\TheStars\build\optimization-ab\experiments\e7\variant_zero\warp\bi0_timing` |

Cross-process repeat raw RGBA SHA identity: baseline `18/18` and `18/18`; candidate `18/18` and `18/18`. Candidate bi0 pack/noise/compare tool walls: pack AMD `12.53s`, pack WARP `12.70s`, noise `0.16s`, compare AMD `31.75s`, compare WARP `31.47s` (all `rc=0`).

#### Zero-Intensity Soft Timing, Skipped-Pass Work, and Noise vs Gain

Skipped passes have zero candidate samples by design (correct inactive semantics), so skipped-pass GPU ms below are the measured **baseline** per-pass means (`prefilter + blurX + blurY` sum) representing the bloom work eliminated in the candidate. `gainOverSe` = mean-of-3-run gain divided by SE of the 3 process-repeat means.

| Group | n | Total GPU gain % mean / med / min / max | Total GPU mean ms base -> var | Total GPU gain ms mean | Skipped baseline bloom pass sum ms avg (prefilter+X+Y breakdown avg) | gain/SE mean / min | StarSplat gain % mean/med | Composite gain % mean/med | CPU submit gain % mean | Frame interval gain % mean |
|---|---:|---|---|---:|---|---|---|---|---:|---:|
| All zero-Soft | 18 | +29.1291 / +26.1222 / +11.2970 / +58.5927 | 0.5562 -> 0.4157 | 0.1405 | 0.1332 (0.0368+0.0483+0.0482) | 113.2 / 2.67 | -4.01 / -0.05 | -10.54 / -8.10 | +18.64 | +27.04 |
| 1080p | 6 | +21.4060 / +14.0877 / +11.2970 / +47.1362 | 0.4555 -> 0.3837 | 0.0718 | 0.0655 (0.0193+0.0232+0.0229) | 72.9 / 2.67 | -5.66 / +0.09 | -17.29 / -17.45 | +20.39 | +22.46 |
| 1440p | 6 | +27.7294 / +19.4059 / +15.5974 / +52.8905 | 0.5171 -> 0.4037 | 0.1133 | 0.1076 (0.0307+0.0385+0.0384) | 102.9 / 54.90 | -5.82 / -0.16 | -11.32 / -11.88 | +18.49 | +24.75 |
| 4K | 6 | +38.2518 / +30.3142 / +26.1088 / +58.5927 | 0.6961 -> 0.4597 | 0.2364 | 0.2265 (0.0602+0.0831+0.0832) | 163.9 / 87.11 | -0.54 / -0.04 | -3.03 / -3.10 | +17.02 | +33.89 |
| 50k catalog | 6 | +48.4105 / +50.0133 / +30.5138 / +58.5927 | 0.2674 -> 0.1304 | 0.1370 | 0.1326 (0.0351+0.0488+0.0486) | 154.8 / 2.67 | -12.00 / -3.22 | -9.61 / -1.65 | +19.31 | +41.03 |
| 400k catalog | 6 | +21.2693 / +19.4059 / +14.0590 / +30.4728 | 0.6479 -> 0.5031 | 0.1448 | 0.1349 (0.0389+0.0480+0.0480) | 85.4 / 54.90 | -0.02 / -0.03 | -7.38 / -8.10 | +18.94 | +21.92 |
| 500k catalog | 6 | +17.7074 / +15.6948 / +11.2970 / +26.1356 | 0.7533 -> 0.6136 | 0.1397 | 0.1320 (0.0362+0.0479+0.0479) | 99.6 / 32.12 | +0.00 / -0.03 | -14.64 / -15.87 | +17.66 | +18.15 |

- Noise characterization (`gpuTotalMs.mean` from retained noise summaries `baseline/hardware/noise_summary.json` and `variant_zero/hardware/noise_summary.json`): baseline 3-repeat relative SD % min/median/max = **`0.0766%` / `0.3122%` / `10.2134%`**; candidate repeat relative SD median = **`0.3637%`**. Gain vs baseline repeat noise: `gainPct / baselineRepeatRelSd` min/median/max = **`3.0x / 80.7x / 211.3x`**; **`18/18`** scenarios have `gainPct` larger than the full baseline 3-run max-min spread (`spreadRel`). The single smallest `t` scenario is `1920x1080_proc50k_softhdr_legacy_bi0` (`+30.51%` gain, `0.0534 ms` saved, `t=2.67`) where one baseline repeat ran higher (`baseRunValues [0.1654, 0.1642, 0.1957]` ms vs variant `[0.1032, 0.1058, 0.1559]` ms — baseline relSD `10.21%` driven by that third repeat, and variant median is far lower in both). Every other scenario has `gain/SE` >= `10` (most `>50`).
- Pass-level note: `StarSplat` pass median gain is `-0.05%` (flat) and `Composite` pass mean/median are slightly negative (`-10.5%` / `-8.1%` on small ~0.03–0.1 ms pass brackets, sub-0.02 ms absolute noise/driver scheduling); the skipped bloom passes (`~0.133 ms` average sum) are cleanly eliminated and total GPU (`0.556 -> 0.416 ms`) and frame interval gains reflect that directly. Candidate skipped pass `sampleCount` = `0` in all reports (`varPass1SampleCount` all 0 vs baseline `120`).

| Scenario ID | Total GPU base ms | Total GPU var ms | Total GPU gain % | gain/SE | Baseline skipped bloom sum ms | Base repeat relSD % | CPU submit gain % | Frame interval gain % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_softhdr_legacy_bi0` | 0.1751 | 0.1217 | +30.51 | 2.7 | 0.0688 | 10.213 | +25.2 | +26.5 |
| `1920x1080_proc50k_softhdr_angular_bi0` | 0.1613 | 0.0853 | +47.14 | 154.6 | 0.0622 | 0.334 | +18.8 | +48.6 |
| `1920x1080_proc500k_softhdr_legacy_bi0` | 0.6532 | 0.5793 | +11.31 | 32.1 | 0.0642 | 0.256 | +15.2 | +13.3 |
| `1920x1080_proc500k_softhdr_angular_bi0` | 0.6538 | 0.5799 | +11.30 | 90.1 | 0.0650 | 0.152 | +18.6 | +14.1 |
| `1920x1080_bundled400k_softhdr_legacy_bi0` | 0.5453 | 0.4686 | +14.06 | 75.9 | 0.0668 | 0.077 | +23.2 | +16.1 |
| `1920x1080_bundled400k_softhdr_angular_bi0` | 0.5443 | 0.4674 | +14.12 | 82.3 | 0.0659 | 0.223 | +21.4 | +16.1 |
| `2560x1440_proc50k_softhdr_legacy_bi0` | 0.2298 | 0.1303 | +43.28 | 64.7 | 0.1081 | 0.472 | +15.9 | +33.8 |
| `2560x1440_proc50k_softhdr_angular_bi0` | 0.2271 | 0.1070 | +52.89 | 230.5 | 0.1058 | 0.294 | +17.1 | +41.1 |
| `2560x1440_proc500k_softhdr_legacy_bi0` | 0.7144 | 0.6030 | +15.60 | 98.6 | 0.1070 | 0.237 | +12.5 | +14.9 |
| `2560x1440_proc500k_softhdr_angular_bi0` | 0.7141 | 0.6014 | +15.79 | 89.5 | 0.1067 | 0.245 | +18.5 | +15.8 |
| `2560x1440_bundled400k_softhdr_legacy_bi0` | 0.6087 | 0.4912 | +19.30 | 54.9 | 0.1088 | 0.533 | +26.9 | +21.7 |
| `2560x1440_bundled400k_softhdr_angular_bi0` | 0.6082 | 0.4895 | +19.51 | 79.3 | 0.1089 | 0.385 | +20.0 | +21.1 |
| `3840x2160_proc50k_softhdr_legacy_bi0` | 0.4048 | 0.1698 | +58.05 | 276.6 | 0.2250 | 0.275 | +21.8 | +48.2 |
| `3840x2160_proc50k_softhdr_angular_bi0` | 0.4061 | 0.1682 | +58.59 | 199.6 | 0.2257 | 0.424 | +17.2 | +48.0 |
| `3840x2160_proc500k_softhdr_legacy_bi0` | 0.8912 | 0.6585 | +26.11 | 199.9 | 0.2240 | 0.200 | +18.2 | +25.6 |
| `3840x2160_proc500k_softhdr_angular_bi0` | 0.8931 | 0.6597 | +26.14 | 87.1 | 0.2254 | 0.312 | +22.9 | +25.2 |
| `3840x2160_bundled400k_softhdr_legacy_bi0` | 0.7899 | 0.5517 | +30.16 | 128.3 | 0.2295 | 0.374 | +8.8 | +26.9 |
| `3840x2160_bundled400k_softhdr_angular_bi0` | 0.7911 | 0.5500 | +30.47 | 91.8 | 0.2295 | 0.535 | +13.3 | +29.6 |

#### Pixel Verification and Visual Inspection

- Zero-intensity Soft before/after pixels: AMD `18/18` bit-identical (`allBitIdentical=True`, worst max/mean/RMS = `0`/`0.0`/`0.0`) vs baseline bi0 AMD pack; WARP `18/18` bit-identical (`allBitIdentical=True`, worst max/mean/RMS all 0) vs baseline bi0 WARP pack. JSONs `variant_zero/pixel_comparison_amd_vs_baseline_bi0.json` and `_warp_vs_baseline_bi0.json`.
- Established star-only / Classic contracts (direct `D3D11RendererTests` runs on WARP, both Release and Debug, isolated APPDATA/CWD, `rc=0`): `C24SoftIntensityZeroMaxDiff=0`, `E7FreshZeroSoftVsClassicMaxDiff=0.000` (float max diff `0.0` — bit-exact between fresh zero-Soft fast path and `Classic` with `BloomIntensity=0` in Off/Linear), `E7PreviewZeroSoftVsClassicMaxDiff=0.000` (also `0.0` with ACES tonemapping + sRGB output + nonzero `ExtinctionPreview`/`DimmingPreview`), summary `D3D11RendererTests: checks=449 failures=0`. Unit tests also verified bit-identical float buffers immediately after nonzero-bloom renders vs fresh/steady zero-Soft (no stale `SoftTempTarget` leak), bit-identical preview/ACES/sRGB transition buffers, and `StateSnapshot` caller state restoration. Both C24 and new E7 tests passed in full CTest.
- Visual inspection via `ReadMediaFile`: `variant_zero/hardware/pixels/2560x1440_proc50k_softhdr_legacy_bi0.png` (`71,696` B) vs `baseline/hardware/pixels/2560x1440_proc50k_softhdr_legacy_bi0.png` (`71,696` B) — byte-identical image content, crisp unbloomed star points on black (expected star-only zero bloom output); also inspected `variant_zero/hardware/pixels/2560x1440_bundled400k_softhdr_angular_bi0.png` (`119,363` B) — clean 400k star field with no artifacts. All zero-Soft outputs visually match baseline.

#### Nonzero Soft HDR and Classic 36-Scenario Verification vs Retained Baseline

- Standard 36-scenario candidate runs (default `BloomIntensity = 0.5` Soft, no `--bloom-intensity` flag): 3 AMD runs `hw_std_1/2/3` walls `11.99s` / `11.26s` / `11.47s` and WARP `warp_std` wall `69.55s`, all `rc=0`, `complete=True`, `referenceGrade=False`, 36 scenarios. Full commands in `candidate_benchmark_runs.json`.
- Standard 36 pixels vs retained E2 same-driver packs: AMD `36/36` bit-identical, WARP `36/36` bit-identical (max/mean/RMS all `0`). Since retained E6 pixels were also `36/36` bit-identical to E2, E7 nonzero Soft and Classic pixels are bit-identical to the current pre-E7 runtime as well.

| Baseline | Group | StarSplat gain % mean / med / min / max | Total GPU gain % mean / med / min / max |
|---|---|---|---|
| vsE2 | All 36 | -0.0603 / -0.0151 / -2.1429 / +2.0036 | -0.0657 / -0.1250 / -0.8329 / +1.2274 |
| vsE2 | SoftHdr 18 (nonzero 0.5) | -0.0345 / -0.0027 / -2.1429 / +2.0036 | -0.0440 / -0.1448 / -0.6345 / +1.2274 |
| vsE6 | All 36 | -0.1573 / -0.0472 / -2.0872 / +0.7850 | +0.1694 / +0.2325 / -0.3677 / +0.8446 |
| vsE6 | SoftHdr 18 (nonzero 0.5) | -0.1667 / -0.0437 / -2.0872 / +0.7850 | +0.2096 / +0.2062 / -0.2536 / +0.8446 |

- Nonzero Soft GPU pass and total timings are flat within noise (`<0.25%` mean total GPU gain vs E6 and `-0.044%` vs E2), as expected because `softZeroBloom` is false on all nonzero Soft and Classic scenarios and runs the original draw/CB/timer path.

#### Tests, Builds, Consumer, and Smoke on Candidate

- Candidate full builds: Release `rc=0` wall `8.12s` (`warning C` = `0`), Debug `rc=0` wall `14.96s` (`warning C` = `0`). (Build hygiene note: an initial test-only lambda used `std::max` which collided with the Windows `max` macro — fixed in test code with plain comparison, then clean 0-warning builds; CLI baseline flag initial double->float assignment warning C4244 fixed with `float` storage before baseline build.)
- Focused CTest 12 suites (GpuTimer/Renderer/State/NativeSafety/Resource/Cubemap/BenchmarkRunner/Export/CLI.TheStarsBenchmark/CLI.TheStarsGenerate/`Generator.ShellSmoke`/`Generator.Version` — CLI smoke exercises new `--bloom-intensity` validation and pass expectations): Release `12/12` PASS (`rc=0`, wall `55.48s`, CTest `55.43 sec`), Debug `12/12` PASS (`rc=0`, wall `152.98s`, CTest `152.94 sec`). Full CTest: Debug `38/38` PASS (`rc=0`, wall `204.86s`, CTest `Total Test time (real) = 204.83 sec`), Release `38/38` PASS (`rc=0`, wall `90.05s`, CTest `Total Test time (real) =  90.02 sec`). `test_doc_audit.py` `rc=0` (`Ran 9 tests ... OK`, 9/9). `D3D11NativeSafetyTests` S03 6 CB Map cases and 68-query count passed unchanged because nonzero Soft bloom path is unmodified.
- Adjacent checks on candidate install prefix (`adjacent_checks.json`): install `rc=0` (`0.33s`); external `find_package` consumer cfg/build/run `rc=[0, 0, 0]` (walls `[2.51, 3.83, 0.28]` s), exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`, CWD files `[]`; installed `--version` `rc=0` stdout `'TheStars Generator 0.1.0\n'`; installed `--smoke` `rc=0` exact stdout `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''`; uses installed `RealSky.bin` = `True`; isolated APPDATA entries = `0`; smoke parity/upload metrics `{"rotationFrameUploadsAdded": 0, "tempExportUploads": 1, "exportRestoreUploads": 1, "requestedMismatchBytes": 0, "bakedMismatchBytes": 122278, "rendererRestoredBitExact": 1, "postExportFrameWithoutReupload": 1}`.

#### Final Preservation, Cleanup, and Retained Evidence Paths

- Candidate state: 14 E7 files retained uncommitted with exact recorded SHAs (`candidateSourceShaMismatches` = `[]`), `CMakeLists.txt` diff `''`, `HEAD` = `c5de62f63c5d06873737528d0eadeba3369601b3` (no commits/pushes). `GATES.md` sha256 `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` unchanged. Real APPDATA exact (`appDataMismatches` = `0`, listing exact `True`); `Documents/TheStars` absent (`False`). All `5222` protected files verified `0` sha256/size/`mtime_ns` mismatches after cleanup. C28 `7` CTest side-effect files restored via baseline `build/windows-msvc/tests/Release/ExportTests.exe` (`rc=0`) and `os.utime` (`7` mtimes restored). Manifest `build/e7_baseline_manifest_tmp.json` deleted after final `0`-mismatch check.
- Cleanup: `work/` contains ONLY `build` (isolated build tree holding E7 candidate Release/Debug binaries). Removed `31` temporary entries from `work/` after transcription into `experiments/e7/` (raw benchmark capture dirs, install prefix, consumer/smoke dirs, isolated APPDATA/CWD dirs, build/test logs, scratch analysis script). Removed `3` `__pycache__` dirs under `tools/` and `tests/` (`0` `__pycache__` remaining) and all temporary `build/e7_*_tmp.py` scripts. No temporary CMake targets were added for E7 (CLI flag is in `tools/benchmark/main.cpp` and retained as part of accepted candidate).

Retained E7 evidence under `build/optimization-ab/experiments/e7/` (`357` files, `68,170,422` bytes = `68.170` MB):
- `experiments/e7/adjacent_checks.json` — `1,006` bytes
- `experiments/e7/candidate_benchmark_runs.json` — `18,541` bytes
- `experiments/e7/candidate_ctest_results.json` — `12,800` bytes
- `experiments/e7/cleanup_and_preservation.json` — `1,063` bytes
- `experiments/e7/e7_ab_analysis.json` — `77,733` bytes
- `experiments/e7/e7_candidate_files.json` — `1,753` bytes
- `experiments/e7/e7_runs_and_tests.json` — `44,893` bytes
- `baseline/` — pre-E7 CLI-only zero-Soft baseline AMD `hardware/bi0_repeat_{1,2,3}/` reports, `hardware/pixels/` (18 PNG + 18 `.rgba.zlib` + manifest), `hardware/noise_summary.json`, WARP `warp/bi0_timing/` reports and `warp/pixels/` bundle, `baseline_zero_soft_runs.json`.
- `variant_zero/` — E7 candidate zero-Soft AMD `hardware/bi0_repeat_{1,2,3}/` reports, `hardware/pixels/`, `hardware/noise_summary.json`, WARP `warp/bi0_timing/` and `warp/pixels/`, `pixel_comparison_amd_vs_baseline_bi0.json`, `pixel_comparison_warp_vs_baseline_bi0.json`.
- `variant_standard/` — E7 candidate default-intensity 36-scenario AMD `hardware/repeat_{1,2,3}/`, `hardware/pixels/`, `hardware/noise_summary.json`, WARP `warp/timing/` and `warp/pixels/`, `pixel_comparison_amd_vs_e2.json`, `pixel_comparison_warp_vs_e2.json`.

### Phase 3 Final Audit — Raw Evidence, Gate Verdicts, and Final Packages (2026-12-26)

- Baseline diff range: `79a0069..e4eb31c` (`37 files changed, 3823 insertions(+), 316 deletions(-)`). Audited `HEAD` = `e4eb31c52ead0b4c2267f0f685c71a2024a66e45` and `origin/main` = `e4eb31c52ead0b4c2267f0f685c71a2024a66e45` (all accepted production code and prior logs already committed and pushed). Accepted: E1 (`711f794`), E2 (`ba7002b`), E6 (`c5de62f`), E7 (`e4eb31c`); E0 baseline (`700c0bd`). Reverted E3/E4/E5: log commits `3a16b80`, `fb426a4`, `68c468b` each verified touching ONLY this `PROGRESS_LOG.md`.
- **No production changes made** (0 blocking defects found). No commits, no pushes. Frozen `GATES.md` untouched (`SHA-256` = `834538ebb328a71459b38d355b36334a189e8b954667a3c24a2edbee8e76ee16` before and after). Full audit report written to `.flybywire/active/2026-12-26_Feature_RenderingOptimizationAB/AUDIT_REPORT.md`; retained audit JSON/logs in `build/optimization-ab/audit/`; new packages in `build/optimization-ab/final-packages/`. Historical `build/release/` packages and acceptance JSON untouched.

#### Gate Verdicts (Frozen Taxonomy)

| Gate | Verdict | Basis |
|---|---|---|
| G1 | **PASS** | E0 baseline timings/noise & pixels retained at 1080p/1440p/4K with 3 AMD repeats (`build/optimization-ab/baseline/`). |
| G2 | **PASS** | All E1–E7 isolated before/after with pass/total/CPU where relevant and explicit accept/revert vs noise (`experiments/e1..e7/`, ledger confirmed). |
| G3 | **PASS** | Classic `18/18` bit-identical E0->current on AMD & WARP; cumulative Soft max `3/255` (mean <= `0.000251`, RMS <= `0.0161`); E6/E7 exact-path pixel checks bit-identical; 1440p current & packaged images visually inspected. |
| G4 | **PASS** | Fresh main Debug/Release builds `rc=0`; full CTest `38/38` PASS both configs; extracted-package consumer, smoke, and repo doc audit pass. |
| G5 | **PASS** | E3/E4/E5 code absent and reverted; accepted E1/E2/E6/E7 documented in docs/changelog/tests; production source committed/pushed at `origin/main = e4eb31c`; only audit `PROGRESS_LOG.md` and `AUDIT_REPORT.md` left uncommitted per explicit no-commit instruction. |

**Session verdict**: `CONTINUE` (all gates `PASS`; session may close by parent workflow).

#### Code / Layout / Reverted-Code Review (`build/optimization-ab/audit/code_and_layout_review.json`)

- Layering clean: Core headers pure domain types; `D3D11Renderer`/`D3D11GpuTimer` own GPU passes/timer masks; `BenchmarkRunner` uses interfaces and scenario `BloomIntensity` for `expectedActive`; CLI/custom flags in `tools/benchmark/main.cpp`; generator policy/UI wiring in `Composition.cpp`/`ImGuiGeneratorView.cpp` with centralized `UiStrings`.
- CPU/HLSL layouts programmatically cross-checked `True`: `GpuStarData`/`StarData` 48 B (magnitude at 28), `StarSplatConstants` 96 B (`c5` 80/92), composite 48 B, prefilter 48 B all match offsets. Pass masks: Classic `0x21`, nonzero Soft `0x2F`, zero-bloom Soft `0x21`; Upscale never active. Per-cohort `ActivePassMask` publication sets `PassGpuTimeValid` and `GpuTimingsFrameSequence` from same `bestMask`/`bestFrameSeq`; `BenchmarkRunner` samples only valid passes inside unique accepted GPU cohorts.
- Rotation/flux/exposure verified once: unrotated `dst.Direction` upload + CB catalog rotation in shader, CPU visible count uses same `RotateDirection`, shader `pow(10.0f, -0.4f * star.ApparentMagnitude)` flux, exposure applied once in `StarSplat`. E6 `VisibleCountValid` stale semantics distinct from `CountsValid`/`CatalogStarCount`; export suppresses internal count work; UI row hidden when `!(CountsValid && VisibleCountValid)`. Zero-bloom `SoftComposite` bound `t1 = hdrSrv` with `BloomIntensity = 0.0` -> exact `0` bloom term and verified `0.0` diff vs Classic star-only. E3/E4/E5 reverted markers absent (`True` on all checks).
- Minor non-blocking note: `D3D11Renderer.h` `GetStatistics` comment says `(other 5 passes valid)` for SoftHdr — applies at `BloomIntensity > 0`; zero-bloom 2-pass rule is accurate in `Render` comment, docs, and changelog. Not edited per audit no-production-change rule.

#### Main `build/windows-msvc` Offline Builds and Full CTest

- Offline configure: `cmake --preset windows-msvc -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` -> `rc=0`, wall `0.99s`. `CMakeCache.txt` backed up before and restored byte-for-byte with original `mtime_ns` afterwards (`cacheRestoredExact = True`). `_deps` git HEAD pins verified exact (`imgui` `1ddd7ee13d12cf2663ca175141e38398fab39711`, `nlohmann_json` `55f93686c01528224f448c19128836e7df245f72`).

| Step | rc | Wall (s) | Result |
|---|---:|---:|---|
| Build `windows-msvc-debug` | 0 | 18.13 | Built Debug runtimes/tests |
| Build `windows-msvc-release` | 0 | 24.19 | Built Release runtimes/tests |
| CTest `--preset windows-msvc-debug` (full) | 0 | 204.61 | `100% tests passed, 0 tests failed out of 38`, CTest `Total Test time (real) = 204.58 sec` |
| CTest `--preset windows-msvc-release` (full) | 0 | 91.35 | `100% tests passed, 0 tests failed out of 38`, CTest `Total Test time (real) =  91.32 sec` |
| Debug `TheStarsGenerator.exe --version` | 0 | — | Exact `'TheStars Generator 0.1.0\n'` |
| `python -B tests/Python.Tests/test_doc_audit.py` | 0 | — | `Ran 9 tests ... OK` (9/9) |

#### Package Rebuild (`tools/build_release_package.py` to `build/optimization-ab/final-packages/`) and Separate Verification

`git status --short` was empty at package build time. Builder `rc=0` wall `5.94s` (built-in pin/21-header/target-export/asset-byte/forbidden checks all passed; 0 staging leftovers). Sidecars and `SHA256SUMS.txt` verified. Historical `build/release/` untouched and still matches its own `SHA256SUMS.txt`; historical acceptance JSON not used or modified.

| Package | New SHA-256 | Size (bytes) | Members | Historical SHA-256 (different from new) |
|---|---|---:|---:|---|
| Binary `TheStarsGenerator-0.1.0-win-x64.zip` | `e0ef51f3c2a19ab1235cb30aed1f47747f363a5a0d375b7c6945cc7c7a64abac` | `63,121,400` | 69 | `0570c9b08f4f0181573d013abaee214c0018cdc680ce3c84d81d3121200c4899` |
| Source `TheStars-0.1.0-source.zip` | `3ce84126f45d8db6902f59875cd5df788a79819f8b647dde455f23db9b1bdc54` | `61,896,268` | 343 | `2ea63e8bb8a2c1554add89bc9d0595a059120b14646285953bc6cf014b321591` |

Separate package verification verdict: **PASS** (`audit/package_verification.json`, `package_runtime_results.json`, `package_build_result.json`):
- Forbidden/path checks: binary 69 members and source 343 members -> 0 `find_forbidden` violations, 0 unsafe `..`/absolute paths, 0 `.flybywire/active` source members, 0 forbidden files on extracted trees even after running exes and Python tools (`PYTHONDONTWRITEBYTECODE=1`).
- Source archive provenance: 343/343 members content-identical to `e4eb31c` git blobs (1 pre-existing CRLF working-tree file `ImGuiDx11Backend.cpp` differs raw bytes by CRLF only; 0 content mismatches after CRLF normalization).
- Extracted binary package: `--version` exact (`rc=0`); `--smoke` exact stdout (`rc=0`, extracted `RealSky.bin` used, BMP `5,760,054` B, `rendererRestoredBitExact=1`, `rotationFrameUploadsAdded=0`); benchmark `--smoke --driver hardware` `rc=0`, `complete=True`, `16/16`, `referenceGrade=False`; benchmark `--custom` (1080p+1440p Classic/Soft Legacy/Angular) `rc=0`, `complete=True`, `8/8`, `referenceGrade=False`, pass sample/active consistency true; custom `--bloom-intensity 0` `rc=0`, 2 scenarios, zero-bloom passes all `expectedActive=false` and `sampleCount=0`, `referenceGrade=False`; packaged `benchmark_pixels.py pack` packed 8 scenarios (`rc=0`); packaged `validate_catalog.py` validated packaged `RealSky.bin` (`109,400` stars, `rc=0`).
- External `find_package` consumer from packaged `docs/INTEGRATION.md` §2 against extracted package: cfg/build/run `rc=[0,0,0]`, exact stdout `'EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144\n'`, stderr `''`.
- Docs links/anchors & licenses: binary 10 md / 107 links checked -> 0 errors, 0 plain http; source 90 md / 148 links checked -> 0 errors, 0 plain http. `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md` byte-identical to repo in both; `CC BY-SA 4.0`, `NonCommercial`, and both pins present.

#### Cumulative Accepted Performance (Separated Scopes, Retained Evidence Cross-Checked)

Chain continuity exact: `E1.varMean == E2.baseMean`, `mean(E0 retained repeat reports) == E1.baseMean`, and `mean(E2 retained repeat reports) == E2.varMean` with max gap `0.0 ms` across all 36 scenarios. Three scopes kept separate and never multiplied together (full detail in `audit/cumulative_performance.json`):

- **Scope A — Default-matrix static SoftHdr GPU cumulative (E0 -> E1 -> E2, default path unchanged by E6/E7)**:
  - Group mean Soft GPU time `0.692067 ms -> 0.632405 ms -> 0.555183 ms`. Mean of per-scenario cumulative gain = **`+20.9285%`** (per-scenario range `+8.9188%` to `+36.822%`; identity `1-(1-g1)(1-g2)` residual `0.0`). Ratio of group mean times reduction = **`+19.779%`**.
  - By resolution (mean of per-scenario cumulative % / ratio of group mean ms %): 1080p `+15.23%` / `+11.98%` (`0.5151 -> 0.4534 ms`), 1440p `+20.46%` / `+17.58%` (`0.6262 -> 0.5161 ms`), 4K `+27.09%` / `+25.55%` (`0.9349 -> 0.6961 ms`).
  - Cumulative pixels vs E0 fresh compare: Classic `18/18` bit-identical on AMD and WARP; SoftHdr worst max `3/255`, worst mean `0.0002439` (AMD) / `0.0002514` (WARP) byte, worst RMS `0.01584` / `0.01609` byte.
  - Classic control cumulative timing mean `+0.50%` median `+0.003%` (Classic code unchanged, pixels bit-identical).
- **Scope B — E6 moving-camera CPU `Render` time (separate CPU metric; interleaved same-code `0` vs `250 ms` policy at 1440p)**: `proc50k` `2.1224 -> 0.0132 ms` (`+99.376%` mean gain), `bundled400k` `16.8141 -> 0.0667 ms` (`+99.603%`), `proc500k` `21.2299 -> 0.0955 ms` (`+99.550%`); visible-count updates/s `340.38 -> 3.75`, `53.37 -> 3.61`, `42.55 -> 3.75` Hz. E6 static GPU unchanged within noise.
- **Scope C — E7 zero-bloom incremental on pre-E7 runtime (which already includes E1/E2/E6; 18 intensity-0 Soft scenarios)**: total GPU gain mean `+29.1291%` (min `+11.297%`); by resolution 1080p `+21.41%`, 1440p `+27.73%`, 4K `+38.25%`; CPU submit `+18.64%` mean. Not compounded into Scope A; E0 had no intensity-0 baseline so no full E0->E7 zero-bloom ratio is fabricated.

#### Audit Preservation, Cache Restoration, and Cleanup

- Protected manifest (`1,610` files: all prior baseline/experiment reports, historical `build/release/` packages and acceptance JSON, C28 export files, prior artifact dirs, `GATES.md`) verified **`0` sha256/size/`mtime_ns` mismatches** (`audit/preservation_summary.json`). C28 restored from pre-audit byte/mtime copies after main CTest.
- Real APPDATA exact (`session.json` sha `43a08b7af9677957cbbfc0cf147bc16e8270297b70ab4840e3c3277f828fe66e` mtime `1798273298328593300`, `settings.json` sha `bbd0e9602e736af4b8d0f4e5ec406f9dffe132a232a0b6794d8811529292c43a` mtime `1798273298322563700`, exact listing `['session.json', 'settings.json']`); `Documents/TheStars` absent.
- Removed `build/optimization-ab/work/` **entirely** (isolated `work/build` tree plus all temporary audit scripts, manifests, backups, extracted packages, smoke/consumer/benchmark scratch). `__pycache__` count = `0` repo-wide. `build/optimization-ab/` contains only `['audit', 'baseline', 'experiments', 'final-packages']`. Main `build/windows-msvc` holds freshly built Debug/Release runtimes with original `CMakeCache.txt` bytes/mtime restored.

Final deliverables: `AUDIT_REPORT.md` (session folder), this `PROGRESS_LOG.md` section, `build/optimization-ab/audit/` evidence files, and `build/optimization-ab/final-packages/` packages (binary `TheStarsGenerator-0.1.0-win-x64.zip` sha `e0ef51f3...abac`, source `TheStars-0.1.0-source.zip` sha `3ce84126...4bdc`).
