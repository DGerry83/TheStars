# TheStars

TheStars is an embeddable real-time C++ and HLSL library for rendering the real sky and deterministic procedural starfields. Its catalog types, generation algorithms, coordinate/color utilities, HLSL, and rendering contracts are designed for direct integration or selective adaptation by other real-time rendering projects.

The repository also contains catalog conversion tools and TheStars Generator, a standalone DirectX/Dear ImGui reference consumer for preview, authoring, save/load, profiling, and cubemap-face export.

## Current Status

Version 0.1.0 is packaged for Windows x64 (`TheStarsGenerator-0.1.0-win-x64.zip` plus installable CMake package). TheStars Generator launches an interactive DPI-aware Win32/D3D11/Dear ImGui window with a real-sky starfield, menu, settings/export/performance tabs, viewport navigation, catalog actions, responsive worker-backed procedural generation with cooperative cancellation and newest-request-wins supersession, synchronous six-face export, and versioned settings/session persistence. Canonical catalog/settings contracts, native STRC I/O, the HYG conversion and validation Python CLIs, and the bundled `RealSky.bin` asset are implemented and tested.

- [Approved design specification](.flybywire/finished/2026-12-24_DesignSpec_TheStars/DESIGN_SPEC.md)
- [Planning worksheet](.flybywire/finished/2026-12-24_NewProject_TheStars/PLANNING_WORKSHEET.md)
- [Implementation plan](.flybywire/finished/2026-12-24_NewProject_TheStars/IMPLEMENTATION_PLAN.md)
- [Agent instructions](AGENTS.md)

## Documentation Guides

- [Consumer integration guide](docs/INTEGRATION.md) — CMake targets, `find_package`, caller-owned D3D11, coordinates, render settings, state/thread/device-loss contracts, profiling API.
- [Generator user guide](docs/GENERATOR.md) — controls, workflows, defaults, save/unlock, generation, export, dialogs, performance tab, troubleshooting.
- [Catalogs and tools](docs/CATALOGS.md) — STRC v4–v6 format, conversion/validation/build CLIs, recipes, determinism, data licensing.
- [Performance and benchmarks](docs/PERFORMANCE.md) — timing definitions, deferred query validity, benchmark commands, report schema, reference measurements.
- [Validation and string inventory](docs/VALIDATION.md) — verification commands, retained evidence locations, and the complete 184-ID Section 7 string audit.

Additional guides: [catalog tools README](tools/README.md) and [MinimalD3D11 external example README](examples/MinimalD3D11/README.md). (Links above are source-tree relative. Release `cmake --install` and `TheStarsGenerator-0.1.0-win-x64.zip` also install `docs/` guides/images, `tools/README.md` and Python catalog tools, and MinimalD3D11 example files, and install package-specific `cmake/PackageREADME.md` as root `README.md` so every package README link resolves inside the extracted package.)

## Requirements

- Windows 10/11 x64 for the generator and D3D11 renderer.
- MSVC with C++20 and Visual Studio 18 2026 for the supplied preset.
- CMake 3.28+.
- Windows SDK 10.0.22621+.
- Python 3.11+ for catalog tools and their tests.

The portable Core target uses only the C++ standard library.

## Configure, Build, and Test

With CMake on `PATH`:

```bash
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
```

On the current development machine, CMake is bundled with Visual Studio rather than on `PATH`. In Git Bash, use:

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug
"$CTEST" --preset windows-msvc-debug
```

Run the bootstrap executable with:

```bash
./build/windows-msvc/Debug/TheStarsGenerator.exe --version
```

Expected output:

```text
TheStars Generator 0.1.0
```

## TheStars Generator Usage

Run `TheStarsGenerator` from the build directory or from an installed package `bin/` directory:

```text
TheStarsGenerator              # opens interactive window (default client 1600x900, minimum 1024x640)
TheStarsGenerator --version    # prints exact "TheStars Generator 0.1.0" and exits 0
TheStarsGenerator --smoke      # runs fixed verification frames on the bundled real sky and exits 0
```

- `--version` does not open a window or initialize COM. Invalid arguments exit with status `2` and print usage on stderr. Interactive windowed startup failure or clean-exit persistence failure exits with status `1` and a diagnostic on stderr.
- Startup loads `settings.json` and `session.json` from `%APPDATA%/TheStars/` (version schema `1`) and restores the saved catalog when present. Missing or invalid settings/session fall back to defaults and the bundled `assets/catalogs/RealSky.bin` (`109,400` stars, catalog rotation `(290, 0, 23.33)`). Clean exit atomically saves both files; files are never written to the current working directory.
- Layout: 28 px top menu bar, 24 px bottom status bar, full remaining viewport (always rendering the active sky — there is no starfield enable toggle), and an opaque right settings panel defaulting to `380 px` (resizable `320–520 px`) with `Starfield`, `Export`, and `Performance` tabs. Starfield sections run in order: Star Catalog, Rendering (including catalog rotation), Main Generation, Advanced Generation.
- Export defaults to `Documents/TheStars/Exports` when no folder is saved. Export and Save overwrite prompts use confirmation dialogs; destructive Delete and Read-Only Unlock require confirmation and cannot target the bundled `RealSky.bin`.
- **Save / Save As persist catalog rotation and explicit unlock**: saving writes the current view rotation into the saved catalog's immutable metadata (preserving ID, recipe version, star records, display name, origin, and provenance) and publishes the saved snapshot as active on owner-thread publication success. Explicit **Unlock for Editing** followed by a successful save also persists `ReadOnly = false`; protected Save As copies keep `ReadOnly = true` while still saving current rotation, and protected in-place Save remains rejected. Successful save clears unsaved/dirty state (rotation edits track dirty independently and revert cleanly), resets temporary unlock, and updates matching catalog-list metadata; repository or publication failures preserve prior active/publisher/path/protection/dirty state.
- Fresh sessions default Star Size Mode to **Legacy** with `LegacyPixelSigma = 0.5 px` — a fixed screen-space Gaussian PSF kernel sigma that stays sharp during zoom (a point-source spread profile for unresolved stars, **not** a star's physical disk diameter); **Angular** sizing (optical angular PSF sigma in arcminutes scaled by FOV and resolution) remains selectable. Fresh sessions start at `60°` vertical FOV and zoom multiplicatively between `1°` and `100°` (`60°` inward notch gives `57°`); existing valid sessions restore their saved star size mode, render settings, and camera FOV unchanged without a schema-version change (`schemaVersion` stays `1`).
- `--smoke` never writes the real user `%APPDATA%`: it uses an isolated temporary app-data root unless `THESTARS_SMOKE_APPDATA_DIR` is set (treated as the app-data base containing `TheStars/`). Setting `THESTARS_PREVIEW_BMP_PATH` during `--smoke` writes a top-down 32-bit BMP of the rendered real sky and UI to that explicit path. Tests always set these paths to isolated temporary directories.

| Input | Action |
|---|---|
| Right mouse drag over viewport | Look (yaw/pitch); respects panel-aware bounds and ImGui mouse capture |
| Mouse wheel over viewport | Multiplicative vertical FOV zoom in `1–100°` (×`0.95` inward / ÷`0.95` outward per notch, clamped) |
| Esc | Release mouse capture |
| Home | Reset camera orientation and FOV |
| F1 | Show/hide settings panel and status bar (top menu bar remains available) |
| Ctrl+O | Load catalog dialog (quiet on Cancel) |
| Ctrl+S | Save active catalog (with overwrite confirmation when needed) |

Dear ImGui `WantCaptureMouse` / `WantCaptureKeyboard` / `WantTextInput` suppress viewport actions while interacting with widgets or text fields. Catalog uploads occur only when the active catalog snapshot changes; export uses the same public `D3D11Renderer` face pipeline. Procedural generation runs on a joined worker (`StandardGenerationExecutor` behind `GenerationJobQueue`); GPU timing collection is instance-owned on the renderer (`D3D11GpuTimer` behind `D3D11Renderer`), described under **GPU Timing and Performance Tab** below.

### Asynchronous Generate, Cancel, and Supersession

- **Generate Catalog** (`generation.generate`) validates the current editable recipe and submits it to `GenerationJobQueue`, then returns immediately without running generation on the UI thread. Submission is rejected for read-only catalogs or invalid settings without cancelling already-running work.
- The presenter pumps `GenerationJobQueue` once per frame on the renderer/UI owner thread **before** `BeginFrame`/ImGui rendering and catalog snapshot upload. Worker completion callbacks only buffer one current completion inside the queue; catalog publication (`CatalogPublisher`), presenter completion mutations, listener delivery, and `D3D11Renderer::SetCatalog` all happen on the owner thread.
- **Newest request wins**: clicking Generate while a job is running (`generation.generating` state text is shown alongside the button) submits a newer request, cancels running work cooperatively, and retains only the newest pending recipe. Superseded, stale, cancelled, duplicate, and late completions never replace the active catalog, base recipe, notifications, or error state. Generate stays labeled **Generate Catalog** and remains available during running work whenever the draft is valid and not read-only.
- Generation settings can be edited while a job runs. The presenter tracks the submitted recipe separately from both the editable draft and active base recipe: on accepted success the submitted recipe becomes the new base recipe; if the editable draft still differs from that base recipe, those edits are kept and generation returns to **Pending** (with the pending hint shown) instead of Idle. On success the generated catalog becomes active and unsaved (dirty, save path cleared).
- **Cancel** (`generation.cancel`, adjacent to Generate while a job runs, via `CancelGeneration()`) requests cooperative cancellation and is quiet: no error dialog or `LastError` entry is set, the previous valid catalog/path/dirty state and publisher snapshot are preserved, `status.generationCancelled` is reported as informational feedback, and generation returns to Pending if the draft differs from the active base recipe or Idle otherwise. Worker-reported `ErrorCode::Cancelled` outcomes use the same quiet path.
- Generation failure (non-cancel) also preserves the previous valid catalog, path, dirty state, and publisher snapshot and returns to Idle or Pending by the unapplied draft while recording an actionable `LastError` and error notification. `NewProceduralSky`, `LoadCatalog`, `DeleteActiveCatalog`, `RestoreSession`, and shutdown cancel/invalidate outstanding work so late results cannot overwrite the newly selected state; Save/Export/Settings actions do not cancel generation.
- Reported generation elapsed milliseconds (`status.generationComplete` `{milliseconds}` and `LastGenerationElapsedMs`, also shown in the Performance tab `CPU Generation` row once a generation has completed validly) measure **submission-to-owner-completion (drain) latency** with `std::chrono::steady_clock`: wall time from accepted `Generate()` submission to owner-thread `PumpGeneration()` completion delivery. This includes worker execution, cooperative cancellation/safe-point checks, and queue/owner pump scheduling latency; it is not isolated generator-loop CPU time and not GPU timing. `GenerationProgress` is `0.0` while submitted/failed/cancelled and `1.0` after accepted success (no per-percent progress is emitted).
- Explicit clean-exit shutdown calls `ShutdownGeneration()`, which cancels active work, removes the queue completion listener, and shuts down/joins the executor before final `settings.json`/`session.json` persistence; presenter/queue/executor destructors repeat idempotent shutdown on every exit path.

### GPU Timing and Performance Tab

- **GPU timing collection**: `D3D11Renderer` owns an instance-local `D3D11GpuTimer` (preallocated bounded ring of `4` in-flight frames, `1` timestamp-disjoint query + `16` timestamp queries per slot; zero steady-state heap allocation; no global mutable state). The `performance.gpuTimings` preference (`GpuTimings` in `settings.json`, default `true`) controls actual GPU query collection via `SetGpuTimingEnabled`, not only visibility. Public `D3D11Renderer` consumers get GPU timing enabled by default and can use `SetGpuTimingEnabled(bool)`, `IsGpuTimingEnabled()`, and `ResetStatistics()` owner-thread without Application dependencies.
- **Nonblocking deferred readback**: all timer `GetData` calls use `D3D11_ASYNC_GETDATA_DONOTFLUSH` at most once per pending slot per frame — no spinning, flushing, or blocking. If all `4` ring slots are pending, new GPU timing collection is skipped for that frame. Only complete, non-disjoint sets (`GetData == S_OK`, `Frequency != 0`, `Disjoint == FALSE`, non-negative finite deltas for total and every active pass) publish together; timestamps use `End` only and disjoint `Begin`/`End` are RAII-balanced on all exit paths. Retained previous-valid GPU values are identified by `GpuTimingsFrameSequence` (the source frame's `FrameSequence`); `FrameSequence` remains the cumulative successful `Render` count. Classic mode marks only `StarSplat` (including its HDR clear) and `Composite` valid and leaves the four Soft passes invalid/`0.0`; SoftHdr marks five active passes valid (`StarSplat`, `BloomPrefilter`, `HorizontalBlur`, `VerticalBlur`, `Composite`) regardless of `BloomIntensity`, with `Upscale` folded into `SoftComposite` and reported inactive/invalid `0.0` (`RenderPass::Upscale` value `4` retained for source compatibility). GPU total measures the complete bracketed renderer pass interval. Disjoint frames, unsupported adapters, disabled timing, and non-removal query failures never produce fabricated timings: unsupported/non-removal query failures disable GPU collection cleanly without failing `Render`, while device removal still latches `DeviceRemoved`.
- **Frame time and FPS**: `FrameTimeMs`/`FrameTimeValid`/`FramesPerSecond` use `std::chrono::steady_clock` sampled once per validated `Render` immediately before GPU pass submission and committed only on `Render` success. They measure the **CPU-observed monotonic interval between consecutive successful `Render` sample points** — including caller work between `Render` calls such as present/vsync wait, ImGui, and catalog sync — not GPU frame time and not isolated `Render`-call duration. First `Render` after creation or `ResetStatistics()` has `FrameTimeValid = false`; both `FrameTimeValid` and `FramesPerSecond` require finite `dt > 0` (`FPS = 1000 / dt`), and frame timing continues updating even when GPU timing is disabled. Internal `RenderCubemapFace` renders are timing-suppressed so export never alters `GetStatistics()` or timer clock/ring state.
- **Performance tab and statistics mapping**: the tab displays valid frame time/FPS and valid GPU total/per-pass values plus catalog/visible star counts and resolution. `CPU Generation` (`performance.cpuGeneration`) is omitted until a completed generation has valid latency; renderer `GetStatistics()` keeps `CpuGenerationTimeMs`/`CpuGenerationTimeValid` at `0.0`/`false`, and the generator maps presenter `LastGenerationElapsedMs` through the documented `RendererStatisticsSource` adapter (`MapCpuGenerationIntoStatistics` / `SnapshotWithCpuGeneration`) over Application's Core-only `IRenderStatisticsSource` boundary (`src/Application/Performance/IRenderStatisticsSource.h`, backed by `TheStars/Core/RenderStatistics.h` with `TheStars/D3D11/RenderStatistics.h` preserved as a forwarding wrapper). `Reset Statistics` (`performance.reset`) invokes `renderer->ResetStatistics()` nonblockingly and never resets presenter generation job state or generation latency history.

### Interactive session cleanup and `--smoke` responsiveness checks

- In interactive mode without `--smoke`, settings and session are read from `%APPDATA%/TheStars/`. Automated sessions set process `APPDATA` to an isolated temporary directory so real user `%APPDATA%` is never touched.
- `--smoke` keeps its fixed 5-frame real-sky verification and exact stdout summary line, and additionally runs deterministic gate-based worker checks (using a `StandardGenerationExecutor` work wrapper around the real `ProceduralCatalogGenerator` in smoke mode only) that render multiple frames while generation is blocked, exercise quiet Cancel with unapplied draft Pending, supersede gated/displaced requests with a 100,000-star newest real generation, verify exact canonical parity with direct generation, and confirm worker join before session persistence. With `THESTARS_SMOKE_METRICS_PATH` set, the written JSON report includes both the C34 export/save review metrics and these raw `async*` responsiveness/cancellation/parity/shutdown metrics.

## GPU Timing Benchmarks (`TheStarsBenchmark`)

`TheStarsBenchmark` (`tools/benchmark/`) is a native reference benchmark CLI built on the reusable Application `BenchmarkRunner` (`src/Application/Performance/BenchmarkRunner.h/.cpp`), `IClock` (`src/Application/Performance/IClock.h`, `MonotonicTimestamp = std::chrono::duration<double, std::milli>`), Infrastructure `SystemClock` (`std::chrono::steady_clock`), and C37 `IRenderStatisticsSource` via `RendererStatisticsSource`. Application benchmark code depends only on Core values and Application interfaces/callbacks (no D3D11, Windows, ImGui, or JSON library). `C36` presenter timing is not retrofitted.

Build with CMake (target `TheStarsBenchmark` is built with the normal `windows-msvc` targets and installed to `bin/TheStarsBenchmark.exe`):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build build/windows-msvc --config Release --target TheStarsBenchmark
```

Exact user commands (from repository root in Git Bash):

```bash
# Short hardware smoke validation (16 scenarios, default warmup=3, frames=12)
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --output-dir build/benchmarks/smoke --overwrite

# Full 32-scenario reference hardware run on AMD hardware (1080p/4K, 50k/100k/500k procedural + bundled 400k, Classic/Soft, Legacy/Angular)
./build/windows-msvc/Release/TheStarsBenchmark.exe --full --driver hardware --output-dir build/benchmarks --overwrite
```

CLI syntax and exit codes:

```text
TheStarsBenchmark (--full | --smoke | --custom) --output-dir <dir> [--driver hardware|warp] [--warmup N] [--frames N] [--budget-ms N] [--sync-timeout-ms N] [--catalog-dir <dir>] [--capture-dir <dir>] [--resolutions <WxH[,WxH...]>] [--catalogs <keys>] [--blooms <modes>] [--sizes <modes>] [--bloom-intensity <float>] [--overwrite]
TheStarsBenchmark --version
TheStarsBenchmark --help
```

- Modes: exactly one of `--full`, `--smoke`, or `--custom` and explicit `--output-dir <dir>` are required. `--driver` defaults to `hardware`; `--driver warp` is allowed with `--smoke` and `--custom` (forbidden with `--full`) and is always labeled non-hardware/non-reference. `--custom` always sets `mode="custom"` and `referenceGrade=false` (even on complete Release hardware runs) and allows selector/capture flags that are rejected with exit `2` on `--full`/`--smoke`: `--resolutions` (`WxH` comma list, default `2560x1440`, dims `[64,8192]`, max 8 unique), `--catalogs` (`proc50k,proc100k,proc500k,bundled400k`, default `proc50k`+`proc500k`+`bundled400k` in canonical pool order), `--blooms` (`classic,softhdr`), `--sizes` (`legacy,angular`), `--bloom-intensity` (finite float `[0, 2]`; overrides `BloomIntensity` on SoftHdr custom scenarios and appends `_bi<tag>` to their scenario IDs, Classic unchanged), and `--capture-dir <dir>` (post-timing pixel readback into raw `.rgba` + `capture_index.json`; tools `tools/benchmark_pixels.py` pack/compare/noise bundle and compare them). See `docs/PERFORMANCE.md` §5–§6 for exact rules.
- Bounds and defaults: `--warmup` integer `[0, 10000]` (full/custom hardware default `20`, smoke hardware `3`, smoke WARP `2`, custom WARP `5`); `--frames` integer `[1, 10000]` (full/custom hardware default `120`, smoke hardware `12`, smoke WARP `6`, custom WARP `30`; target unique GPU samples equal `--frames`); `--budget-ms` integer `[1, 600000]` per-scenario measured loop budget in milliseconds (full/custom default `30000`, smoke default `10000`); `--sync-timeout-ms` integer `[50, 60000]` max per-event sync wait (default `250` hardware, `5000` WARP). `--catalog-dir` overrides the directory of `hyg_v42_tycho2_400k.bin` (otherwise `<exe>/../assets/catalogs` installed layout, `<exe>/assets/catalogs`, then build-tree source `assets/catalogs`).
- Exit codes: `--version` prints exact `TheStarsBenchmark 0.1.0` and exits `0` (no COM/device init). Usage errors, unknown/duplicate flags, missing values, out-of-range numbers, missing mode/output-dir, `--help`, and `--full --driver warp` exit `2` with `Usage:` and diagnostic on stderr and create no files. Exit `0` only when the run completes (`complete: true` in reports) and all reports are written. Runtime/catalog load/render/sync failures, scenario incompleteness, `--driver hardware` unavailability, or overwrite refusal exit `1` with an actionable diagnostic on stderr; after scenarios have run, incomplete reports are still written with `complete: false` and structured `errors` (never fabricated measurements).
- Output files (atomically written via `WindowsFileSystem::WriteAtomic`; without `--overwrite` all four are pre-checked and refusal leaves existing files byte-untouched): `benchmark_report.json` (full model including raw sample arrays), `benchmark_summary.csv` (one row per scenario, empty cell for null stats), `benchmark_report.md` (human-readable tables and semantics), `environment.json` (raw environment metadata and measurement/config block). The benchmark executable never reads or writes `%APPDATA%` and never modifies input catalogs or the CWD.

Full and smoke matrices and measurement semantics:

- **Full matrix (`32` scenarios)**: ordered `resolution` (`1920x1080`, `3840x2160`) -> `catalog` (`proc50k`, `proc100k`, `proc500k`, `bundled400k`) -> `bloom` (`Classic`, `SoftHdr`) -> `size` (`Legacy`, `Angular`). Smoke default matrix (`16` scenarios) uses the same order with `proc50k` and `bundled400k`. All scenarios share a fixed `Camera{}` (`Right (1,0,0)`, `Up (0,1,0)`, `Forward (0,0,1)`, `60°` vertical FOV) and `RenderSettings{}` defaults with only `Bloom` and `SizeMode` overridden (`LegacyPixelSigma=0.5 px`, `AngularSigma=1.0` arcmin unchanged; `Exposure=3.0`, `BloomThreshold=0.08`, `BloomIntensity=0.5`, `Tonemapping=ACES`, `Output=Srgb`). Offscreen caller RTV is `DXGI_FORMAT_R8G8B8A8_UNORM` (matches generator swapchain format). Every scenario stores its immutable `std::shared_ptr<const Catalog>` snapshot. Procedural recipes are `GenerationRecipe{}` defaults (matching `assets/config/default.recipe.json`: `Seed=12345`, `HeroCount=128`, `AlgorithmVersion=1`) with only `Count` set to `50000`/`100000`/`500000`; full 22 `generation.*` values are embedded in JSON.
- **CPU generation & load timing**: procedural catalogs are generated once per run before scenarios via synchronous `ProceduralCatalogGenerator::Generate(recipe)` on the calling thread with duration measured by `SystemClock` (`cpuGenerationTimeMs`, `cpuGenerationTimeValid=true`, reused across that catalog's scenarios — synchronous generation loop wall time, not presenter submission-to-drain latency). Bundled 400k is loaded once via `StrcCatalogRepository::Load` with measured `catalogLoadTimeMs` (`catalogLoadTimeValid=true`) and `cpuGenerationTimeValid=false` (`cpuGenerationTimeMs` JSON `null`).
- **Synchronization strategy (`offscreen_flush_event_sync`)**: offscreen loop with `0` swapchain `Present` (`vsync=false`). A preallocated ring of `8` `D3D11_QUERY_EVENT` objects is used outside measurement: each iteration issues `End` on a free event query and calls `context->Flush()` once, then bounded nonblocking `GetData(..., D3D11_ASYNC_GETDATA_DONOTFLUSH)` (`yield` between checks, per-event timeout `maxEventWaitMs` via real monotonic `steady_clock`) for older events so at most `2` GPU frames are in flight — preventing C37's 4-slot nonblocking timer ring from being starved while avoiding full-frame staging pixel readbacks in the loop. Event timeout or error fails the scenario cleanly. Remaining events drain on scenario change and run end; all COM objects are `ComPtr`-owned and released on every exit path. (`D3D11GpuTimer` itself still never flushes, blocks, or spins.)
- **Clock intervals and CPU submit**: `BenchmarkRunner` calls `IClock::Now()` once after warmup (`scenarioStart`/`prevIterationEnd` anchor) and exactly 3 times per measured-phase loop iteration: `tBeforeRender` (before `RenderFn`, which is solely `D3D11Renderer::Render`), `tAfterRender` (`cpuSubmitMs = tAfterRender - tBeforeRender`), and `tEnd` after `SyncFn` and `IRenderStatisticsSource::Snapshot()` (`observedFrameIntervalMs = tEnd - prevIterationEnd`, then `prevIterationEnd = tEnd`). Only finite intervals `> 0` ms enter frame stats. Frame intervals are collected only for the first `MeasuredFrames` measured iterations (`measuredIterations` = that count); extra bounded drain-only loop renders (`totalLoopIterations` counts all measured-phase render loop iterations) continue GPU polling after intervals are done so trailing ring results can publish without inflating interval counts. Loop terminates when both `measuredIterations == MeasuredFrames` and accepted GPU sample count reaches `TargetGpuSamples`, or at bounded `maxLoopIterations = max(MeasuredFrames, TargetGpuSamples)*4 + 64` or scenario clock budget (`scenarioBudgetMs`). Reported FPS is measured offscreen non-vsync throughput for this strategy, never a vsync-throttled or universal hardware FPS guarantee.
- **GPU dedup and cohorts**: a snapshot is evaluated only when `GpuTotalTimeValid` and `GpuTimingsFrameSequence != 0`; each strictly increasing `GpuTimingsFrameSequence` above the post-warmup baseline is evaluated at most once (`lastEvaluatedGpuSourceSeq` cursor advances on evaluation), so retained or stale previous samples are never double-counted. A GPU total cohort is accepted only when total and every `PassGpuTimeValid` pass value are finite `>= 0` (otherwise `rejectedGpuSampleCount` increments and no partial cohort is stored). Per-pass stats draw from accepted GPU total cohorts where `PassGpuTimeValid[p]` is true. Classic expects StarSplat & Composite active; SoftHdr expects all 6.
- **Statistics**: `frameIntervalMs`, `fps` (per-interval `1000/dt`), `cpuSubmitMs`, `gpuTotalMs`, and `passGpu[p].stats` report `{count, valid, min, mean, median, max}` with `median` = exact sorted median (mean of two middles for even count). JSON writes `null` for min/mean/median/max when `count == 0` (never fake `0.0`), plus `fpsFromMeanFrameIntervalMs` (`1000/mean(frameIntervalMs)` or `null`) and raw sample arrays for independent recomputation.
- **`referenceGrade` and Debug runs**: `referenceGrade` in JSON/report is `true` only for a non-Debug (`Release`) `--full` hardware (`isHardware=true`) run with all `32` scenarios complete at requested frame/GPU targets. Debug builds, smoke runs, WARP runs, and all `--custom` runs label `referenceGrade=false` and Markdown prints an explicit non-reference banner; never cite Debug timings as hardware reference numbers. Timing-on/off pixel equivalence is verified by C37's `D3D11GpuTimerTests` (part of full CTest and C37 reference evidence), not claimed per benchmark run without a pixel comparison.

## Catalog Conversion and Validation Quick Start

Python 3.11+ standard-library tools convert HYG v42 CSV to checked `STRC` v6 catalogs and validate `STRC` v4–v6 files. Run from the repository root after CMake configure/build (outputs below go into the existing `build/` directory):

```bash
python tools/convert_hyg.py --input tests/data/synthetic_stars.csv --output build/doc_synthetic_limit2.bin --limit 2
python tools/validate_catalog.py build/doc_synthetic_limit2.bin
```

With an explicit local HYG v42 CSV path, a limited brightest-N conversion and validation is:

```bash
python tools/convert_hyg.py --input path/to/hyg_v42.csv --output build/real_limited.bin --limit 10000 --name "HYG v42 Sample"
python tools/validate_catalog.py build/real_limited.bin
```

For full option details (`--limit`, `--strict`, `--overwrite`, `--name`), full asset rebuild via `tools/build_real_sky.py`, and test/install commands, see [tools/README.md](tools/README.md).

`assets/catalogs/RealSky.bin` contains 109,400 real-sky stars (492 heroes) with catalog rotation `(290, 0, 23.33)` and is derived from the HYG Database v42 by Astronexus (including ESA Hipparcos data), licensed under CC BY-SA 4.0 (data license separate from TheStars' MIT code license). See [DATA_LICENSE.txt](DATA_LICENSE.txt) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Expanded HYG v42 + non-Hipparcos Tycho-2 catalogs are also packaged and validate out of the box (plain and `.csv.gz` CSV inputs are supported):

```bash
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_250k.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_400k.bin
```

Expanded files (`assets/catalogs/hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`, and `assets/data/hyg_v42_tycho2_400k.csv.gz`) combine HYG CC BY-SA 4.0 data with Tycho-2 data under **CC BY-NC 3.0 IGO (NonCommercial restriction)** — they are not CC BY-SA-only. See [DATA_LICENSE.txt](DATA_LICENSE.txt) and [tools/README.md](tools/README.md).

## Procedural Catalog Generation (TheStarsGenerate)

`TheStarsGenerate` is a native CLI (`tools/generate_catalog.cpp`, CMake target `TheStarsGenerate`) that loads a complete versioned JSON generation recipe, runs the deterministic C17 procedural generator, and writes a checked `STRC` v6 catalog atomically.

Syntax and exit codes:

```text
TheStarsGenerate <recipe.json> <output.bin> [--overwrite]
```

- Exit `0` on success; prints `Generated <count> stars to <output.bin>` on stdout.
- Exit `1` on recipe load/validation failure, generation failure, missing output parent directory, or I/O/overwrite failure; actionable errors go to stderr.
- Exit `2` on usage errors (wrong argument count, unknown flag, or empty paths); usage line goes to stderr.
- Without `--overwrite`, an existing output file is preserved and the command fails with exit `1`. Parent directories are never created automatically.
- Generated catalogs have `50,000` stars, `128` heroes, and `STRC` v6 header flags `6` (`HasCustomName` + `IsProcedural`, `ReadOnly` clear) for `assets/config/default.recipe.json`.

Recipe files (`assets/config/recipe.schema.json`, `assets/config/default.recipe.json`) are JSON with root keys `schemaVersion` (`1`), `algorithmVersion` (`1`), and `settings`. `settings` contains all 22 `generation.*` descriptor IDs (such as `generation.algorithmVersion`, `generation.seed`, `generation.count`) with no missing or unknown keys. Only schema version 1 and algorithm version 1 are accepted; unsupported versions return an explicit error rather than migrating or applying defaults.

Run from the repository root in Git Bash (creates an isolated `build/procedural` build tree and writes `build/user_procedural.bin`; the first configure downloads the pinned nlohmann/json commit once):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural
"$CMAKE" --build build/procedural --config Release --target TheStarsGenerate
./build/procedural/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/user_procedural.bin --overwrite
python tools/validate_catalog.py build/user_procedural.bin
```

Expected output ends with:

```text
Generated 50000 stars to build/user_procedural.bin
Validation passed: build/user_procedural.bin (50000 stars).
```

### Offline / vendored nlohmann/json builds

nlohmann/json is pinned to commit `55f93686c01528224f448c19128836e7df245f72` (`v3.12.0`) via CMake `FetchContent` and used privately by Infrastructure only. To build without network access, point `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` at a local nlohmann/json checkout at that commit (containing `include/nlohmann/json.hpp`) and set `FETCHCONTENT_FULLY_DISCONNECTED=ON`:

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural-offline \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="C:/path/to/nlohmann-json" \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON
"$CMAKE" --build build/procedural-offline --config Release --target TheStarsGenerate
./build/procedural-offline/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/user_procedural.bin --overwrite
python tools/validate_catalog.py build/user_procedural.bin
```

`FETCHCONTENT_FULLY_DISCONNECTED=ON` performs no download or update step; use it with `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` (or only after the build directory has already populated the dependency). To share one downloaded checkout across multiple build directories, set `-DFETCHCONTENT_BASE_DIR=<shared-cache-dir>`.

Release commands:

```bash
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

## Repository Layout

- `include/TheStars/` — public Core and D3D11 headers.
- `src/Core/` — standard-library-only domain logic.
- `src/Application/` — use cases and abstractions.
- `src/Infrastructure/` — file formats, rendering, export, UI, and platform implementations.
- `shaders/` — reusable HLSL source.
- `tools/` — Python conversion and validation CLIs.
- `assets/` — catalogs, configuration, data, and templates.
- `examples/` — external-consumer integrations.
- `tests/` — native, Python, golden-data, and rendering verification.
- `docs/` — integration and user documentation.
- `.flybywire/` — workflow sessions, research, environment, and indices.

## Dependencies

Core has no third-party dependencies. Infrastructure JSON persistence uses nlohmann/json `v3.12.0` pinned to immutable commit `55f93686c01528224f448c19128836e7df245f72` via FetchContent (header-only source population linked privately to Infrastructure; Core, Application, D3D11, and exported package targets never expose it). The generator uses Dear ImGui `v1.93.1` pinned to immutable commit `1ddd7ee13d12cf2663ca175141e38398fab39711` privately on `TheStarsGenerator` only (with build-time `fxc`-compiled precompiled ImGui DX11 shader blobs, so no runtime shader compiler is required). Versions and pins are recorded in `cmake/dependencies.cmake`; offline source overrides (`FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON`, `FETCHCONTENT_SOURCE_DIR_IMGUI`, `FETCHCONTENT_FULLY_DISCONNECTED`) are supported. An isolated offline build uses `-DFETCHCONTENT_SOURCE_DIR_IMGUI=<local-imgui-checkout> -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=<local-nlohmann-checkout> -DFETCHCONTENT_FULLY_DISCONNECTED=ON`.

## Licensing

- **Code**: original code is MIT-licensed (`LICENSE`). Third-party MIT notices for Dear ImGui and nlohmann/json are included in full in `THIRD_PARTY_NOTICES.md` (which is installed alongside `LICENSE` in `cmake --install` trees).
- **HYG-only data** (`assets/catalogs/RealSky.bin`): derived from HYG Database v42 (Astronexus, including ESA Hipparcos-associated data), licensed **CC BY-SA 4.0** (<https://creativecommons.org/licenses/by-sa/4.0/>, source <https://github.com/astronexus/HYG-Database>). Attribution and share-alike apply; no Tycho-2 NonCommercial restriction applies to `RealSky.bin`.
- **Expanded HYG + Tycho-2 data** (`hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`, `assets/data/hyg_v42_tycho2_400k.csv.gz`): combine HYG v42 (**CC BY-SA 4.0**) with non-Hipparcos **Tycho-2** rows (**CC BY-NC 3.0 IGO**, <https://creativecommons.org/licenses/by-nc/3.0/igo/>, source <https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259>). These files are **not CC BY-SA-only** and carry the **NonCommercial restriction**. Verbatim notices are in `assets/data/hyg_v42_tycho2_NOTICE.txt` and `assets/data/Tycho2_ReadMe.txt`.
- **Install-tree scope**: current `cmake --install` (`cmake/packaging.cmake`) copies **all** of `assets/` into the install prefix, so install trees include those Tycho-2 NonCommercial files even when only HYG-only `RealSky.bin` is used by default. Distribution of an install tree must retain `LICENSE`, `DATA_LICENSE.txt`, and `THIRD_PARTY_NOTICES.md` and comply with both data licenses. Procedurally generated catalogs not derived from HYG are original works (`DATA_LICENSE.txt`). Full terms and notice links: `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, and [Catalogs and tools](docs/CATALOGS.md).
