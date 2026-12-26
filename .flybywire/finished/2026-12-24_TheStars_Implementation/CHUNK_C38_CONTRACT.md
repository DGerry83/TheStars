# Chunk Contract: Benchmark Runner and Reference Reporting

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C38
## Advances Milestone: M11

### Scope

- Implement a reusable Application benchmark runner driven by `IClock` and `IRenderStatisticsSource`, plus Infrastructure `SystemClock` and a native hardware benchmark executable.
- Produce reproducible 1080p/4K reference reports across 50k/100k/500k procedural catalogs and the bundled 400k Tycho-2 catalog, both bloom modes, and both star-size modes.
- Expose a documented CLI suitable for user testing and retain machine-readable and human-readable results. Do not begin the C39 native fault-injection audit.

### Inputs (must exist before starting)

- C37 is implemented with nonblocking timestamp profiling, source-frame IDs, validity flags, frame time/FPS, and `RendererStatisticsSource` adapter.
- Existing real/expanded catalogs and deterministic procedural generator are validated.
- AMD Radeon RX 6750 XT hardware is available for reference measurements; WARP remains correctness-only.

### Outputs (must be created/changed)

- `src/Application/Performance/IClock.h`
- `src/Application/Performance/BenchmarkRunner.h/.cpp`
- `src/Infrastructure/Timing/SystemClock.h/.cpp`
- Native benchmark executable source and minimal CMake/install/test registration
- Focused benchmark/clock/CLI tests and documentation
- Retained ignored `build/benchmarks/` JSON/CSV/Markdown reports and raw environment metadata
- `IMPEDIMENTS.md` Phase 0 disagreements and raw evidence

### Required Behavior

- `IClock::Now()` returns a monotonic timestamp with explicit units; `SystemClock` uses `std::chrono::steady_clock`. Do not retrofit C36 presenter timing onto this new interface.
- Application benchmark code depends only on Core values and Application interfaces/callbacks; no D3D11/Windows/ImGui/JSON-library dependency.
- Each scenario has an immutable catalog snapshot, explicit dimensions/settings, warmup and measured-frame counts, and a checked render callback. Failures identify the scenario and stop or mark the report incomplete rather than emitting fabricated measurements.
- Collect frame intervals through the clock and GPU statistics through `IRenderStatisticsSource`. Use `GpuTimingsFrameSequence` to accept each complete GPU result at most once; never treat a retained previous sample as a new frame.
- Report sample counts, validity, min/mean/median/max or clearly documented equivalents, frame time/FPS, total GPU and valid per-pass timings, catalog/visible counts, resolution, bloom and star-size modes, and CPU generation latency where measured.
- Benchmark execution uses a documented synchronization/presentation strategy that prevents the C37 bounded nonblocking ring from being starved by an unthrottled offscreen loop. Separate CPU render-submission time, observed frame interval, and GPU timings; do not call vsync-throttled FPS a hardware-wide guarantee.
- Capture executable version/configuration, scenario parameters, UTC report time, OS, CPU, GPU name/vendor/device IDs/driver, and hardware-vs-WARP status. Hardware reference reports require actual hardware results; WARP-only results are correctness evidence and explicitly labeled.
- Full matrix covers 1920×1080 and 3840×2160; deterministic 50k/100k/500k procedural catalogs; bundled `hyg_v42_tycho2_400k.bin`; Classic and Soft HDR; Legacy and Angular. The same fixed recipes and camera are documented and reproducible.
- CLI supports at least a documented full hardware run and a short validation/smoke run with explicit output directory, bounded frame counts, and actionable usage/error exit codes. Existing CLIs remain unchanged.
- Reports are written atomically where practical, never overwrite input catalogs or real APPDATA, and use explicit user/test output paths.

### Native / Hot-Path Checklist

- **Process-global state**: none; benchmark devices/targets/statistics adapters are scoped per run.
- **Hot-path allocation**: measurement storage reserved to documented maxima; steady renderer calls retain zero allocation. Report generation may allocate after measurement.
- **Resource symmetry**: all D3D11/COM/window/query resources release on scenario failure, cancellation, and clean shutdown; bounded loops cannot wait indefinitely for samples.

### Verification

- Unit tests with fake clock/statistics/render callback cover unique GPU sample acceptance, stale deduplication, incomplete/disjoint/invalid results, bounded waiting, min/mean/median/max calculations, failure paths, and report values.
- CLI tests cover usage, short run, explicit outputs, failure propagation, and schema/content validation.
- Full hardware matrix runs successfully and produces inspected JSON/CSV/Markdown with all required scenarios and environment fields. Run a shorter Debug correctness validation; do not present Debug timings as hardware reference results.
- Repeat selected scenarios to check report stability and confirm timing-on/off pixel equivalence from C37 remains valid.
- Full Debug/Release CTest and external installed-package consumer pass; benchmark target introduces no public library dependency leak.
- Retain raw benchmark outputs for user testing; preserve all previous validation images/exports and real user state.
- Clean temporary outputs/caches. Do not commit or push; the implementation lead reviews, commits, and pushes.

### Rollback

- Remove benchmark runner/clock/executable/tests/docs and retained new reports. Preserve C37 timing implementation and all existing runtime behavior.
