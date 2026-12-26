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
| E1 | Fold Upscale into Composite | Pending | Pending |
| E2 | Pair blur samples bilinearly | Pending | Pending |
| E3 | Precompute frame FOV/sigma/exposure | Pending | Pending |
| E4 | Rotate directions during upload | Pending | Pending |
| E5 | Precompute magnitude-to-flux during upload | Pending | Pending |
| E6 | Optional/rate-limited visible count | Pending | Pending |
| E7 | Zero-intensity Soft bloom fast path | Pending | Pending |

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
