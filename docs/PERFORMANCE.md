# Performance, GPU Timing Semantics, and Benchmark Reports

This guide defines TheStars' timing fields, nonblocking deferred GPU query rules, profiling controls, generator Performance tab mapping, native `TheStarsBenchmark` CLI commands/exit codes, report schemas, and reference hardware results with their measured environment and interpretation boundaries.

Related guides: [INTEGRATION.md](INTEGRATION.md), [GENERATOR.md](GENERATOR.md), [CATALOGS.md](CATALOGS.md), [VALIDATION.md](VALIDATION.md), [tools/README.md](../tools/README.md).

## 1. What Is Measured vs What Is Not (Key Distinctions)

| Pair people confuse | In TheStars | Never confuse with |
|---|---|---|
| **Observed offscreen loop FPS** (`TheStarsBenchmark` `fps`, `fpsFromMeanFrameIntervalMs`) | Offscreen render-to-RTV loop with **no swapchain `Present`** (`vsync = false`) synchronized by bounded `D3D11_QUERY_EVENT` waits keeping at most `2` GPU frames in flight. Measures offscreen submission/throughput cadence between loop end timestamps (`tEnd - prevIterationEnd`) | Interactive window FPS (paced by `IDXGISwapChain::Present(vsync ? 1 : 0, 0)` — with Vsync ON it targets monitor refresh interval and blocks/vsync-waits at present; with Vsync OFF it is interactive loop cadence), monitor refresh rate, or a universal FPS guarantee |
| **CPU render submit** (`cpuSubmitMs` in benchmark) | `tAfterRender - tBeforeRender` around **only** `RenderFn` (which is solely `D3D11Renderer::Render` — command submission on CPU, excluding external event sync and statistics snapshot) | Observed frame interval (`tEnd - prevIterationEnd`, which includes `Render` + `SyncFn` event sync waits + next-frame RTV clear + stats snapshot + loop bookkeeping between `tEnd` anchors) |
| **Presenter generation latency** (`LastGenerationElapsedMs`, Performance tab `CPU Generation` row, `status.generationComplete`) | `steady_clock` wall time from accepted `Generate()` submission (`Queue_->Submit` success) to **owner-thread completion delivery** (`PumpGeneration` draining completion into `ApplyGenerationCompletion`). Includes worker generation, cancellation/safe-point checks, queue buffering, and frame-cadence pump delay | Benchmark synchronous generation time (`cpuGenerationTimeMs`) and isolated generator loop time |
| **Benchmark synchronous generation time** (`cpuGenerationTimeMs`) | `SystemClock` (`steady_clock`) measured **once per procedural catalog pool entry before scenarios** around synchronous `ProceduralCatalogGenerator::Generate(recipe)` on the calling thread (`tools/benchmark/main.cpp` `BuildProceduralPoolEntry`). Reused across all scenarios using that catalog (`catalogFileSizeBytes = 0` for procedural pool entries; bundled 400k uses `catalogLoadTimeMs` instead) | Presenter submission-to-drain latency above, or per-scenario render cost |

No library timer ever spins, sleeps, flushes a context, or blocks a render thread. `TheStarsBenchmark` does perform external bounded event waits (`yield` between `DONOTFLUSH` polls) **outside** the benchmark timer itself so its offscreen GPU timing ring drains deterministically — that synchronization belongs to benchmark harness `SyncFn`, not `D3D11GpuTimer`.

## 2. `RenderStatistics` Fields and Validity Flags

**Visible-count refresh policy**: `D3D11Renderer` defaults to `minimumVisibleCountRefreshInterval = 0` (every-change behavior, `VisibleCountValid` always true after successful `Render`). `SetMinimumVisibleCountRefreshInterval(ms)` (finite `>= 0` only; invalid values rejected `InvalidInput` with no side effects) enables a monotonic `std::chrono::steady_clock` minimum interval between camera-only CPU culling passes with zero steady allocation. First/discrete changes (`SetCatalog`, `ResizeTarget`, `RenderSettings` change) and `ResetStatistics` always force a fresh count on the next `Render`; camera-only changes within the interval reuse `CachedVisibleCount` with `VisibleCountValid = false` (and `CountsValid = true`, `CatalogStarCount` unchanged), while returning to the last counted camera or reaching interval expiry marks it valid again. The interactive generator opts into `250 ms` and hides the Performance tab `Visible Stars` row whenever `!(CountsValid && VisibleCountValid)` rather than showing a reused count. `RenderCubemapFace` suppresses internal visible-count computation and restores all count/cache/timer/statistics fields so export outputs and published statistics are identical under any policy. `BenchmarkRunner` keeps default every-change renderers and additionally only records scenario counts from snapshots with `CountsValid && VisibleCountValid`.

`include/TheStars/Core/RenderStatistics.h:24-53` defines the struct (also reachable via forwarding header `include/TheStars/D3D11/RenderStatistics.h` so existing callers including `<TheStars/D3D11/RenderStatistics.h>` continue to compile unchanged). `D3D11Renderer::GetStatistics() const noexcept` returns a trivially copied value with **zero heap allocation**.

| Field(s) | Type | Populated by `D3D11Renderer`? | Exact meaning and validity rule |
|---|---|---|---|
| `FrameSequence` | `uint64_t` | Yes | Cumulative successful `Render` count since creation or `ResetStatistics()` (`Impl_->Statistics.FrameSequence += 1` at end of successful `Render`). Starts `0`, first successful `Render` makes it `1`. `RenderCubemapFace` never changes it. Failed `Render` calls do not increment it. |
| `CatalogStarCount` | `uint64_t` | Yes | Number of stars in current uploaded catalog (`Impl_->CatalogCount`, set to `static_cast<uint64>(count)`). Refreshed in `Statistics` after each successful `Render` and `CatalogStarCount` also set on `SetCatalog` (`Impl_->Statistics.CatalogStarCount` on `SetCatalog`), with `CountsValid` set true on successful `Render`. |
| `VisibleStarCount` | `uint64_t` | Yes | CPU-projected count of catalog stars passing visibility/projection test (`ProjectStar` culling after catalog rotation on CPU) for the camera/settings/target of the last computed count. Exact for current frame inputs iff `VisibleCountValid` is true; when an interval policy reuses a cached count (`VisibleCountValid = false`) this holds that last computed value (not a newly computed or fabricated value). Always `<= CatalogStarCount`. |
| `CountsValid` | `bool` | Yes | `true` after first successful `Render` (set at `D3D11Renderer.cpp` success tail alongside counts/dimensions), `false` initially and after `ResetStatistics()` until next successful `Render`. Unaffected by interval-based visible-count staleness — check `VisibleCountValid` for whether `VisibleStarCount` is current. |
| `VisibleCountValid` | `bool` | Yes | `true` after a successful `Render` iff `VisibleStarCount` was freshly computed on that frame or cached value already matches current camera/settings/target; `false` when a positive visible-count refresh interval reused an older count after a camera-only change. Default `false` in `RenderStatistics{}`, and set `false` by `SetCatalog`, `ResizeTarget`, interval-policy change, and `ResetStatistics()` until the next successful `Render`. |
| `TargetWidth`, `TargetHeight` | `uint32_t` | Yes | Caller render target dimensions from last successful `Render` (`target.Width`/`target.Height`); `0` initially and right after `ResetStatistics()` until next successful `Render` (note internal allocated HDR dimensions remain allocated until resize — `Statistics` fields are published per-render). |
| `FrameTimeMs` | `double` ms | Yes | CPU-observed monotonic interval in milliseconds (`CurrentSampleMs_ - LastFrameSampleMs_`, values from `D3D11GpuTimer` `NowMonotonicMs()` backed by `std::chrono::steady_clock` — `D3D11GpuTimer.cpp:422-430, 509-539, 561-572`). `CurrentSampleMs_` sampled once per `BeginFrame` at start of `Render` GPU pass setup (immediately before pass brackets/query Begin calls, when `!Impl_->SuppressTiming`). |
| `FrameTimeValid` | `bool` | Yes | `true` only after **two** successful non-cubemap `Render` calls (i.e. `HasLastFrameSample_` true and `dt` finite and `> 0.0`). First `Render` after `Create` or `ResetStatistics()` has `FrameTimeValid = false` and `FrameTimeMs = 0.0`. Non-finite or `<= 0.0` `dt` sets `FrameTimeMs = 0.0`, `FrameTimeValid = false`, `FramesPerSecond = 0.0`. Committed only on `Render` success (`CommitFrame(true)`); failed `Render` runs `AbortFrameIfActive()` (`CommitFrame(false)`) leaving prior frame clock values unchanged. Continues updating even when GPU timing is disabled (`SetGpuTimingEnabled(false)` — `BeginFrame` samples `CurrentSampleMs_` before its `if (!Enabled_) return;` check and `CommitFrame` still runs when `!SuppressTiming`). |
| `FramesPerSecond` | `double` | Yes | `1000.0 / FrameTimeMs` when `FrameTimeValid` and finite `fps > 0.0`, else `0.0` (`D3D11GpuTimer.cpp:517-537`). |
| `CpuGenerationTimeMs`, `CpuGenerationTimeValid` | `double` / `bool` | **No — always `0.0` / `false`** | `D3D11Renderer` never writes these fields (left at struct defaults `0.0`/`false` except reset defaults same). Generator maps presenter `LastGenerationElapsedMs` into them only in `RendererStatisticsSource` adapter for Performance tab display (§4). External `D3D11Renderer` users measure their own generation calls or leave them false. |
| `GpuTotalTimeMs` | `double` ms | Yes (timer) | GPU elapsed time between total start/end timestamps for last published complete non-disjoint GPU set (`GpuTimingsFrameSequence_`), computed from `uint64` GPU tick delta converted to ms as `(endTick - startTick) * 1000.0 / static_cast<double>(disjoint.Frequency)` (when `endTick >= startTick`, else `-1.0` -> rejected). `0.0` when `GpuTotalTimeValid` false. |
| `GpuTotalTimeValid` | `bool` | Yes (timer) | True iff a complete non-disjoint GPU set has been published since last clear/disable/reset (`GpuTotalTimeValid_` / `HasGpuTimings()`). Cleared to `false` and `GpuTotalTimeMs` to `0.0` by `SetGpuTimingEnabled(false)`, `ResetStatistics()`, non-removal timer failure (`HandleQueryFailure` `ClearPublishedGpu()`), or device removal. **Retained** across disjoint/incomplete polls (disjoint polls drop that slot and retain prior published set — `PollPending` lines `295-299` only clear `slot.Pending = false` and `continue`). |
| `PassGpuTimeMs[6]`, `PassGpuTimeValid[6]` | `double[6]` / `bool[6]` | Yes (timer) | Per-pass GPU durations indexed by `RenderPass` enum. `StarSplat` includes visibility evaluation, local/block prefix scans, ordered scatter, and the indirect star draw (`StarSplat=0`, `BloomPrefilter=1`, `HorizontalBlur=2`, `VerticalBlur=3`, `Upscale=4`, `Composite=5`, `Count=6`). Published as one cohort with total — only complete sets where all required timestamps for `ActivePassMask` were issued and read without failure publish together. Classic active mask = StarSplat + Composite only (`ActiveMaskForMode`: `(1<<StarSplat) | (1<<Composite)`); inactive Soft pass entries have `PassGpuTimeValid[p] = false` and `PassGpuTimeMs[p] = 0.0`. SoftHdr with `BloomIntensity > 0` active mask = five active passes (`StarSplat`, `BloomPrefilter`, `HorizontalBlur`, `VerticalBlur`, `Composite` — mask `0x2F`); SoftHdr with `BloomIntensity == 0` uses the zero-bloom fast path with active mask = `StarSplat` + `Composite` only (`0x21`, passed via `D3D11GpuTimer::BeginFrame(bloomMode, seq, softZeroBloom)`), so `BloomPrefilter`, `HorizontalBlur`, `VerticalBlur`, and folded `Upscale` all have `PassGpuTimeValid[p] = false` and `PassGpuTimeMs[p] = 0.0` (`ExpectedActive=false` and zero samples in `BenchmarkRunner` via `ExpectedPassActive(scenario.Bloom, scenario.Settings.BloomIntensity, p)`). `RenderPass::Upscale = 4` is retained in the enum for source compatibility but folded into `SoftComposite` (`BloomTexture` at `t1` samples the half-res blurred `SoftTempTarget` directly at the same `uv` with the same `linearSampler`), so `Upscale` is inactive: `PassGpuTimeValid[4] = false` and `PassGpuTimeMs[4] = 0.0` on every published SoftHdr set. |
| `GpuTimingsFrameSequence` | `uint64_t` | Yes (timer) | Source `FrameSequence` of the issuing `Render` whose GPU set last published (`slot.FrameSequence` set at `BeginFrame(settings.Bloom, Impl_->Statistics.FrameSequence + 1)` when beginning the render that later commits). Use it to identify retained/previous GPU values vs fresh samples and to deduplicate samples in external loops. `0` when no GPU set published/cleared. |
| `HasGpuTimings()` | method -> `bool` | Yes | Inline helper `return GpuTotalTimeValid;` (`RenderStatistics.h:41-44`). |

Each active pass duration uses the same conversion `(passEnd - passStart) * 1000.0 / freq`. Any candidate with negative (`end < start` -> `-1.0`), non-finite, or negative-ms total/pass values is rejected (`valid = false`) and dropped from pending (`slot.Pending = false`) without altering previously published values (`PollPending`, `D3D11GpuTimer.cpp:370-415`).

### Pass scope definitions

- `StarSplat`: includes the internal HDR target clear plus star splat draw pass bracket (total GPU bracket wraps the bracketed renderer pass interval — total start/end timestamps bracket the whole bracketed renderer pass sequence so `GpuTotalTimeMs` measures the complete bracketed renderer pass interval; star pass timing `StarSplat` includes its HDR clear per `README` GPU timing section).
- Soft HDR active passes: `BloomPrefilter` (half-res bloom prefilter into `SoftTempTarget`), `HorizontalBlur` (`SoftTempTarget` -> `SoftBlurTarget`) and `VerticalBlur` (`SoftBlurTarget` -> `SoftTempTarget`) (both blurs use paired bilinear sampling of Gaussian taps `(1,2), (3,4), ..., (13,14)` with tap `15` unpaired — `17` fetches/pixel instead of `31` with preserved weights, weighted offsets, `BloomSpread` scaling and symmetric ± sampling via `linearSampler` mip 0), and `Composite` (final composite sampling full-res `HdrTarget` at `t0` and half-res blurred `SoftTempTarget` at `t1` directly with `linearSampler` and `uv = position.xy * InvScreenSize` — Upscale fold removes the separate full-res `SoftFullBloomTarget` texture/RTV/SRV, `SoftUpscalePS` pixel shader object, Upscale constant-buffer upload, fullscreen upscale draw, and Upscale GPU timestamp pair). `RenderPass::Upscale` (`4`) remains in the enum for source compatibility and is reported inactive (`expectedActive=false`, `PassGpuTimeValid[4]=false`, `PassGpuTimeMs[4]=0.0`, zero samples). Classic mode has `Composite` active alongside `StarSplat` and does not run Soft prefilter/blur passes, so the four Soft pass flags are invalid/`0.0`. When SoftHdr has `BloomIntensity == 0.0F`, `D3D11Renderer` skips the prefilter, horizontal-blur, and vertical-blur CB uploads/draws/timestamp brackets entirely and runs only `StarSplat` and `SoftComposite` (so active pass mask is `StarSplat` + `Composite` = `0x21` and the three bloom passes plus `Upscale` are invalid/`0.0` with zero benchmark samples); `SoftComposite` is retained for tonemapping/sRGB/preview factors with CB `BloomIntensity = 0.0` and binds the finite `HdrTarget` SRV at `t1` so the `BloomTexture * BloomIntensity` term is exact zero without sampling stale or unwritten `SoftTempTarget`. Nonzero SoftHdr and Classic pass structure/behavior are unchanged. The `measurement.passSampleDefinition` JSON string records this folded pass policy.

## 3. Nonblocking Deferred GPU Query Ring (`D3D11GpuTimer`)

- **Preallocated ring**: `kGpuTimerRingCapacity = 4` in-flight frame slots and `kGpuTimerTimestampsPerSlot = 16` timestamp queries per slot plus `1` `D3D11_QUERY_TIMESTAMP_DISJOINT` query per slot (`src/Infrastructure/Rendering/D3D11/D3D11GpuTimer.h:16-17, 54` — `17` `ID3D11Query` objects per slot × `4` slots = `68` query objects preallocated at `Initialize`; creation failures fail `Initialize` cleanly and `D3D11Renderer::Create` fails `RenderInitializationFailed` or timer removal code on device removal — C39 `C04` fault matrix tested all `10` timer creation failure ordinals with `badCases=0`).
- **Collection only when enabled & supported**: `D3D11GpuTimer` has `Enabled_` (user preference via `SetGpuTimingEnabled`) and `Supported_` (set false permanently for that timer instance on query creation/read failure — timer instance does not re-enable itself after non-removal query failure; `D3D11Renderer` can only re-enable user `Enabled_` flag, `Supported_` remains false until new renderer instance). Device removal error sets `DeviceRemovedError_` and `Render` surfaces `DeviceRemoved`.
- **Nonblocking poll discipline**: `PollPending()` runs inside `BeginFrame` (and returns immediately when `!Enabled_ || !Supported_ || DeviceRemovedError_`). For each pending slot it calls `GetData` on the disjoint query with `D3D11_ASYNC_GETDATA_DONOTFLUSH`:
  - `S_FALSE` -> slot not ready yet, leave pending, do not spin (`continue`).
  - Failed HRESULT -> `HandleQueryFailure(hr)` (`DropPendingTracking()`, `ClearPublishedGpu()`, `Supported_ = false`, and if `IsRemovalHResult(hr)` or `GetDeviceRemovedReason()` failed -> set `DeviceRemovedError_ = true` and `DeviceRemovedPlatformCode_`; `Render` then fails `DeviceRemoved` when `HasDeviceRemovedError()` is true).
  - `S_OK` with `Frequency == 0 || Disjoint != FALSE` -> mark that slot no longer pending (`slot.Pending = false`) and continue — no timing published from disjoint/zero-frequency frame, previous published set retained.
  - Requires `slot.IssuedTimestampMask` to contain all `RequiredMaskForActiveMask(slot.ActivePassMask)` bits (total start/end plus start/end of every active pass — `RequiredMaskForActiveMask` maps each active pass `p` to timestamp indices `2*p` and `2*p+1` and total indices `kGpuTimerTotalStartIndex`/`kGpuTimerTotalEndIndex` — `D3D11GpuTimer.cpp:68-79`). Incomplete issue mask drops slot without publishing.
  - Timestamp `GetData` calls also use `D3D11_ASYNC_GETDATA_DONOTFLUSH`; `S_FALSE` or failure handled without publishing partial values (failure -> `HandleQueryFailure` path). Deltas computed only from complete non-disjoint sets and validated finite/non-negative before publishing a set (total and active pass deltas validated — negative delta rejected per C37 test suite). When multiple pending slots are ready and valid in the same poll, `PollPending` selects the candidate with the **largest `SubmissionIndex`** (most recently submitted valid ready set, `if (!haveBest || slot.SubmissionIndex > bestSubIndex)` at `D3D11GpuTimer.cpp:399-407`), publishes its total/pass values together as one cohort (`PassGpuTimeValid_[p] = active` for that candidate's `bestMask`, `PassGpuTimeMs_[p] = active ? bestPassMs[p] : 0.0` — inactive passes explicitly set invalid and `0.0` on each publication), and sets `GpuTimingsFrameSequence_ = bestFrameSeq` (that candidate's issuing render frame sequence). All ready slots examined are marked `slot.Pending = false` so completed/older slots are not re-polled or re-dated to current frame.
- **Ring saturation**: when no free slot (`chosen == kNoActiveSlot` — all 4 slots `Pending`) `BeginFrame` skips starting GPU timestamps for that frame (returns without setting an active slot — GPU collection skipped for that frame only; `Render` still draws normally and frame clock still updates via `CurrentSampleMs_` sample). No CPU wait, no flush, no overwrite of pending query data.
- **Balanced Begin/End queries and teardown**:
  - Disjoint query is `Begin` at frame start when slot chosen and `End` at `CommitFrame` (or `EndGpuTimestamps`) with `DisjointOpen_` flag ensuring every `Begin` has matching `End` (`CommitFrame` closes open disjoint at `:543-547`; `AbortFrameIfActive` calls `CommitFrame(false)` which also ends open disjoint before marking `slot.Pending = false` because `completeSet` requires `renderSucceeded` true!). Failed frames therefore never leave a slot pending and never leak unbalanced query state.
  - Disable (`SetEnabled(false)`): if enabled state changed to false, calls `AbortFrameIfActive()` (closes any open disjoint query on context), `DropPendingTracking()` (clears slot `Pending` tracking without issuing `GetData` drain waits), and `ClearPublishedGpu()`; sets `Enabled_ = false`. No draining or GPU waits. Debug-layer warnings `408`/`410` (`QUERY_*_ABANDONING_PREVIOUS_RESULTS`) from reusing `Begin`/`End` on abandoned query objects are expected debug-layer advisory warnings ("This is valid; but unusual.") — audited and explicitly classified in C39 (`D01`/`D02` sections) with `0` errors/corruption.
  - Destruction: `D3D11GpuTimer` releases its `ComPtr` `ID3D11Query` members (`ResetAllComQueries`) without issuing flush/drain loops (`LiveQueryObjectCount()` tracks live query object count and `D3D11GpuTimerTests` verifies exact query object release on teardown — `L02` `timerIterations=20 badCases=0`).
  - Internal export renders: `RenderCubemapFace` sets `Impl_->SuppressTiming = true` for its internal `Render` calls and restores previous flag via `timingSuppressGuard` (`ScopeExitGuard`) so export calls `Render` with `SuppressTiming = true` — `BeginFrame`/`CommitFrame`/`ApplyToStatistics` skipped inside `Render` (`if (!Impl_->SuppressTiming)` guards around `BeginFrame`, `CommitFrame`, and `ApplyToStatistics` — verified `D3D11Renderer.cpp` `Render` guards), leaving `GetStatistics()`, `FrameSequence`, frame clock, and GPU query ring completely untouched.

### Profiling control methods on `D3D11Renderer` (owner thread, all nonblocking)

| Method | Behavior |
|---|---|
| `SetGpuTimingEnabled(bool enabled) noexcept` | Calls `GpuTimer.SetEnabled(enabled)` then `GpuTimer.ApplyToStatistics(Impl_->Statistics)` (`D3D11Renderer` `SetGpuTimingEnabled`). Default at creation is `true`. `SetEnabled` no-ops when `Enabled_` already equals requested value (so calling with `true` every frame in a render loop does not reset timers). On `true -> false` transition aborts active frame bracket cleanly, drops pending tracking without draining, and clears published GPU values immediately (`GetStatistics().GpuTotalTimeValid` and `HasGpuTimings()` become `false` immediately); `FrameTimeMs`/`FrameTimeValid`/`FrameSequence` preserved. `false -> true` sets `Enabled_ = true` (if `Supported_` still true); new GPU values appear asynchronously once a full non-disjoint set completes. |
| `IsGpuTimingEnabled() const noexcept` | Returns `Impl_->GpuTimer.IsEnabled()` (user `Enabled_` flag, not `Supported_` — after non-removal failure `IsGpuTimingEnabled()` may still report user flag state while `Supported_` false disables actual collection). |
| `ResetStatistics() noexcept` | Calls `Impl_->GpuTimer.Reset()` and `Impl_->Statistics = RenderStatistics{}` (`D3D11Renderer` `ResetStatistics`). `GetStatistics()` immediately equals `RenderStatistics{}` (all zeros, `false` validity flags, `FrameSequence = 0`). Next `Render` starts `FrameSequence` from `0` -> `1` and refreshes counts/target dims with `FrameTimeValid = false`. Does not clear catalog, RTV, or allocated target geometry. Nonblocking — does not drain in-flight GPU queries. |

## 4. Generator Performance Tab Mapping (`RendererStatisticsSource`)

`D3D11Renderer::GetStatistics()` always leaves `CpuGenerationTimeMs = 0.0` and `CpuGenerationTimeValid = false`. To display the generator's procedural generation latency without introducing Application dependencies into `TheStarsD3D11`, the generator uses an Application interface `TheStars::IRenderStatisticsSource` (`src/Application/Performance/IRenderStatisticsSource.h`, method `Snapshot() const noexcept` returning `RenderStatistics`) and the concrete adapter declared in `src/Infrastructure/Rendering/RendererStatisticsSource.h` (included by `src/Composition.cpp:16`, instantiated at `Composition.cpp:1044` as `RendererStatisticsSource statisticsSource(*renderer)`):

- `RenderStatistics MapCpuGenerationIntoStatistics(RenderStatistics statistics, double cpuGenerationTimeMs, bool cpuGenerationTimeValid) noexcept` (free function in header): copies the passed `RenderStatistics` and overlays only `CpuGenerationTimeMs`/`CpuGenerationTimeValid`. When `cpuGenerationTimeValid` is false or `cpuGenerationTimeMs` is non-finite or negative, sets `CpuGenerationTimeValid = false` and `CpuGenerationTimeMs = 0.0` (header doc comment); otherwise sets the supplied latency and `CpuGenerationTimeValid = true` without mutating other fields.
- `RendererStatisticsSource` class (implements `IRenderStatisticsSource`):
  - `Snapshot() const noexcept override` forwards `D3D11Renderer::GetStatistics()` unchanged (renderer CPU-generation fields stay `0.0`/`false`).
  - `SnapshotWithCpuGeneration(double cpuGenerationTimeMs, bool cpuGenerationTimeValid) const noexcept` calls `MapCpuGenerationIntoStatistics` on the renderer snapshot with the supplied presenter latency — generator calls this per frame at `Composition.cpp:1731` (`const RenderStatistics stats = statisticsSource.SnapshotWithCpuGeneration(...)`).
- Consequently:
  - Performance tab omits `CPU Generation` row on fresh launch until a procedural generation has completed validly (`LastGenerationElapsedValid == true`), and shows it in `%.1f ms` format thereafter (`ImGuiGeneratorView.cpp` `if (stats.CpuGenerationTimeValid)`).
  - `Reset Statistics` button invokes only `renderer->ResetStatistics()` — does not clear presenter `LastGenerationElapsedMs_`/`LastGenerationElapsedValid_`, so an already-valid `CPU Generation` row remains visible after a stats reset while frame/GPU rows clear until subsequent frames publish. Full row table and formats in [GENERATOR.md](GENERATOR.md#9-performance-tab-and-statistics-mapping).
  - Benchmark runner (`BenchmarkRunner` in Application layer) depends only on `IClock`, `IRenderStatisticsSource`, Core values, and callbacks — no D3D11, Windows, ImGui, or JSON types in Application runner headers. Native CLI supplies snapshots via its stats source callback; its scenario `cpuGenerationTimeMs` fields come from pool `ProceduralCatalogGenerator` timing, not from `RenderStatistics::CpuGenerationTimeMs` (§1 and §6).

## 5. Native Benchmark CLI (`TheStarsBenchmark`)

Target `TheStarsBenchmark` (`tools/benchmark/main.cpp`, `tools/benchmark/benchmark_io.cpp`; runner `src/Application/Performance/BenchmarkRunner.cpp`). Built in normal Windows builds and installed by `cmake --install` into `<prefix>/bin/TheStarsBenchmark.exe` (executable file, not an exported CMake target in `TheStarsTargets.cmake`).

### 5.1 Build and exact command syntax

Build (from repository root, CMake from VS18 or on `PATH`):
```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build build/windows-msvc --config Release --target TheStarsBenchmark
```
For machine-specific CMake/CTest paths, alternate build directories, offline FetchContent options, and build troubleshooting, see [BUILDING.md](BUILDING.md).

Exact usage line (`tools/benchmark/main.cpp` constant `kUsageLine`):
```text
TheStarsBenchmark (--full | --smoke | --custom) --output-dir <dir> [--driver hardware|warp] [--warmup N] [--frames N] [--budget-ms N] [--sync-timeout-ms N] [--catalog-dir <dir>] [--capture-dir <dir>] [--resolutions <WxH[,WxH...]>] [--catalogs <keys>] [--blooms <modes>] [--sizes <modes>] [--bloom-intensity <float>] [--overwrite]
```
`TheStarsBenchmark --version` and `TheStarsBenchmark --help` are also supported early-exit forms.

### 5.2 Flags, bounds, and defaults

Duplicate occurrences of mode/value flags are rejected as usage errors (`std::array<bool, 15> seenFlags` tracks the 15 mode/value option slots 0–14; `--overwrite` is tracked by its boolean field so duplicate `--overwrite` is also rejected with exit `2`).

| Option | Required | Default | Bounds / allowed values |
|---|---|---|---|
| `--full`, `--smoke`, or `--custom` | Exactly one required | none | `--full` = full 32-scenario reference matrix (`mode="full"`); `--smoke` = 16-scenario short matrix (`mode="smoke"`); `--custom` = selectable A/B/baseline matrix (`mode="custom"`, always `referenceGrade=false`). None or multiple -> usage error exit `2` |
| `--output-dir <dir>` | Yes (for runs) | none | Non-empty path string. Explicit destination folder for the 4 report files; created automatically if missing. Benchmark **never** reads or writes `%APPDATA%` and never writes to CWD implicitly |
| `--driver <hardware\|warp>` | No | `hardware` | Exact strings `hardware` or `warp` (case-sensitive). `--driver warp` allowed with `--smoke` and `--custom`; `--full --driver warp` is a usage error (`--full reference matrix requires hardware driver; use --smoke --driver warp for WARP correctness.`, exit `2`) |
| `--warmup <N>` | No | Full/custom hardware: `20`; smoke hardware: `3`; smoke WARP: `2`; custom WARP: `5` | Integer in `[0, 10000]` (`ParseBoundedInt` decimal digits only via `from_chars` full-string parse). Warmup frames run before anchor timestamps (`WarmupCompleted` counted) |
| `--frames <N>` | No | Full/custom hardware: `120`; smoke hardware: `12`; smoke WARP: `6`; custom WARP: `30` | Integer in `[1, 10000]`. Used for **both** `MeasuredFrames` (`targetFrames`) and `TargetGpuSamples` (`targetGpu` = `cli.Frames`) |
| `--budget-ms <N>` | No | Full/custom: `30000` ms; smoke: `10000` ms | Integer milliseconds in `[1, 600000]` per-scenario measured-phase clock budget (`scenarioBudgetMs` — maximum wall span from post-warmup `scenarioStartTime` anchor to `prevIterationEnd` before stopping for budget exhaustion). Parsed as bounded integer, stored `double` ms |
| `--sync-timeout-ms <N>` | No | Hardware: `250` ms; WARP: `5000` ms | Integer in `[50, 60000]` ms — per-event `WaitEventBounded` max monotonic `steady_clock` wait for one event query (`maxEventWaitMs` in report `measurement`) |
| `--catalog-dir <dir>` | No | `""` (auto search) | Overrides directory containing `hyg_v42_tycho2_400k.bin` (used whenever `bundled400k` is in the selected pool — always for `--full`/`--smoke`, for `--custom` when selected). When non-empty, uses `<catalog-dir>/hyg_v42_tycho2_400k.bin` directly. When empty, searches candidates 1 `<exeDir>/../assets/catalogs/...`, 2 `<exeDir>/assets/catalogs/...`, 3 `<THESTARS_SOURCE_DIR>/assets/catalogs/...` in order |
| `--resolutions <WxH[,WxH...]>` | No — **custom only** | `2560x1440` | Comma-separated `WxH` entries, each dimension integer `[64, 8192]`, `1`–`8` unique entries (duplicates rejected). Preserves input order. Rejected with exit `2` on `--full` or `--smoke` |
| `--catalogs <key[,key...]>` | No — **custom only** | `proc50k,proc500k,bundled400k` (canonical pool order) | Tokens from exact set `proc50k`, `proc100k`, `proc500k`, `bundled400k`; duplicates or unknown tokens rejected exit `2`. Pool is built in canonical order (`proc50k`, `proc100k`, `proc500k`, `bundled400k` filtered to selection) so only selected catalogs are generated/loaded. Rejected on `--full`/`--smoke` |
| `--blooms <mode[,mode...]>` | No — **custom only** | `classic,softhdr` | Exact lowercase tokens `classic`, `softhdr`; duplicates or unknown/case-mismatched tokens rejected exit `2`; emitted in canonical order `Classic`, `SoftHdr`. Rejected on `--full`/`--smoke` |
| `--sizes <mode[,mode...]>` | No — **custom only** | `legacy,angular` | Exact lowercase tokens `legacy`, `angular`; duplicates or unknown/case-mismatched tokens rejected exit `2`; emitted in canonical order `Legacy`, `Angular`. Rejected on `--full`/`--smoke` |
| `--bloom-intensity <float>` | No — **custom only** | unset (keeps `RenderSettings{}` default `0.5` on SoftHdr) | Finite float in `[0, 2]` (canonical `render.bloomIntensity` range); `NaN`, non-numeric, `< 0`, `> 2`, duplicates, missing value rejected exit `2`. Overrides `RenderSettings.BloomIntensity` on SoftHdr custom scenarios only (Classic scenarios unchanged) and appends `_bi<tag>` to Soft scenario IDs (`0` -> `_bi0`, `0.5` -> `_bi0p5`) and `BloomIntensity=...` to labels. `mode` stays `custom` and `referenceGrade` stays `false`. Rejected on `--full`/`--smoke` |
| `--capture-dir <dir>` | No — **custom only** | `""` (capture off) | Non-empty path. When set, after timing run and report write and complete check succeed, renders each scenario onto a clean benchmark-format RTV (4 settle frames + 1 capture frame with bounded event sync each, outside timing) and writes raw `<scenarioId>.rgba` + `capture_index.json` via `WriteAtomic`. Refuses existing capture files without `--overwrite` before writing any capture file (exit `1`, reports already written). Rejected on `--full`/`--smoke` |
| `--overwrite` | No | false | Allows replacing existing report files (and capture files if `--capture-dir` set). Without it all 4 target report paths are pre-checked at write time and capture destinations pre-checked before capture |

Pixel pack/compare/noise helper (`tools/benchmark_pixels.py`, Python 3.11+ stdlib only, tool script not part of renderer):
- `pack --raw-dir <dir> --out-dir <dir> [--overwrite]`: validates `capture_index.json` and raw sizes, computes raw RGBA `sha256` and channel min/max/mean, writes lossless `zlib` `.rgba.zlib` (verified round-trip on disk) and lossless 8-bit RGBA `.png` plus `pixel_manifest.json`, and only after all writes succeed deletes raw `.rgba` scratch files.
- `compare --baseline <dir> --candidate <dir> [--output <json>]`: decompresses and verifies raw SHA-256s of both bundles (scenario ID sets and dimensions must match) and computes per scenario `bitIdentical`, `changedRgbSampleCount`/`Fraction` (denominator `N = 3*width*height` RGB samples), `maxAbsDiffByte` (`0..255`), `meanAbsDiffByte`, `rmsByte`, normalized `/255.0` values, and `alphaMaxAbsDiffByte`.
- `noise --reports <r1.json> <r2.json> ... [--output <json>]`: requires `>= 2` complete reports with identical scenario ID lists; computes for `frameIntervalMs.mean`, `gpuTotalMs.mean`, `cpuSubmitMs.mean`, `fpsFromMeanFrameIntervalMs`, and each `pass:<Name>.mean` for expected-active passes the across-run `runValues`, `mean`, `median`, `min`, `max`, `spreadAbs`, `spreadRel` (`(max-min)/mean`), `sampleStddevDdof1` (`ddof=1`), and `relativeSampleStddev` with definitions embedded in JSON.

### 5.3 Exit codes, `--version`, `--help`, stdout/stderr formats

- `--version` (sole arg): exit `0`, stdout exact `TheStarsBenchmark 0.1.0\n`, no COM/device init.
- `--help` (sole arg): **exit `2`**, stdout empty, stderr two lines (`PrintUsageWithError`, `tools/benchmark/main.cpp:75-83, 105-108`):
  ```text
  TheStarsBenchmark benchmark CLI help
  TheStarsBenchmark (--full | --smoke | --custom) --output-dir <dir> [--driver hardware|warp] [--warmup N] [--frames N] [--budget-ms N] [--sync-timeout-ms N] [--catalog-dir <dir>] [--capture-dir <dir>] [--resolutions <WxH[,WxH...]>] [--catalogs <keys>] [--blooms <modes>] [--sizes <modes>] [--bloom-intensity <float>] [--overwrite]
  ```
- Usage errors (all above exit `2`): stderr first line is specific diagnostic detail (non-empty detail printed first, then `kUsageLine`), no stdout, no files created. Diagnostics examples: `Missing required --full, --smoke, or --custom mode and --output-dir.`, `Exactly one of --full, --smoke, or --custom must be specified.`, `--output-dir is required and must be explicit.`, `--resolutions is only valid with --custom.`, `Duplicate flag: --frames`, `Unknown argument: ...`, `--full reference matrix requires hardware driver; use --smoke --driver warp for WARP correctness.`
- Runtime run failures or incomplete runs: exit `1`. Stderr diagnostics include:
  - COM init failure: `COM initialization failed (HRESULT=...)`
  - device creation failure: `Failed to create requested D3D11 device (driver=..., HRESULT=...). Hardware run requires a hardware GPU.`
  - renderer create failure: `D3D11Renderer::Create failed: <message>`
  - event query preallocation failure: `Failed to preallocate benchmark D3D11 event query <i>`
  - incomplete scenarios after run: `Benchmark incomplete: <N> failed scenario(s); first failed=<id>. Partial report marked complete=false written to <outputDir>` (note semicolon `; first failed=` segment omitted when `FailedScenarioIds` empty e.g. final drain failure). Partial report is written with `complete: false` and structured `errors` array (and `failedScenarioIds`) — never fabricates measurements. Each `errors` element has exactly 4 keys (`benchmark_io.cpp:557-567`): `code` (numeric `ErrorCode` integer), `message` (string), `field` (string or JSON `null`), `platformCode` (integer or JSON `null`; `Error.Path` is not serialized into `errors` objects). `StopOnFailure` is `true` (`tools/benchmark/main.cpp:1005`, `BenchmarkRunOptions::StopOnFailure` default `true`), so `BenchmarkRunner` **breaks after the first failed scenario** (`BenchmarkRunner.cpp:453-455`) — partial `scenarios` array contains only scenarios executed up to and including that failed scenario (`scenarios` length can be `< expectedScenarioCount`), `failedScenarioIds` contains failed scenario ID(s) up to that stop, and `completedScenarioCount` counts scenarios completed before failure.
  - pre-scenario catalog generation/load failure (e.g. missing `hyg_v42_tycho2_400k.bin` or pool generation failure): `writeFailureBeforeScenarios` lambda (`tools/benchmark/main.cpp:906-926`) builds a default `BenchmarkReport` with `complete = false`, `referenceGrade = false`, `expectedScenarioCount = 0`, `completedScenarioCount = 0`, empty `scenarios` array, and one `errors` entry and calls `WriteBenchmarkReports` (honoring `cli.Overwrite`); if that report write fails it also prints `Benchmark failure report write failed: <message>` to stderr, then prints `Benchmark catalog setup failed: <message>` to stderr and exits `1`. Post-run report write failure (`tools/benchmark/main.cpp:1031-1034`) prints `Write benchmark reports failed: <message>` on stderr and exits `1`. After scenarios, runner performs a final `DrainAllEvents` (`tools/benchmark/main.cpp:1022-1031`): if final drain fails, appends error to `report.Errors`, sets `report.Complete = false` and `report.ReferenceGrade = false`, writes reports, and exits `1` via the incomplete branch.
  - Overwrite refusal without `--overwrite` (`BenchmarkIo::WriteBenchmarkReports`, `tools/benchmark/benchmark_io.cpp:775-791`): pre-checks all 4 report filenames in `outputDir` **before** `create_directories` or writing any file; first existing file fails with `FileWriteFailed` message `"Report output file already exists (pass --overwrite to replace): <path>"` field `"outputDir"`, CLI prints `Write benchmark reports failed: <message>` on stderr and exits `1`, leaving all 4 existing report files byte-untouched. This pre-check runs **at report write time** (`tools/benchmark/main.cpp:919` on pre-scenario failure report or `tools/benchmark/main.cpp:1031` after scenarios — there is no earlier pre-scenario overwrite check of report files in `main.cpp`): existing files themselves are never modified without `--overwrite`, but compute time of a run has already been spent before refusal is reported at write time. Writes use `WriteAtomic` per file.

- Success exit `0` stdout exact format (`tools/benchmark/main.cpp:1050-1054`):
  ```text
  TheStarsBenchmark complete: mode=<full|smoke|custom> scenarios=<completed>/<expected> referenceGrade=<0|1> outputDir=<dir>
  ```
  stderr empty on clean success (our verification captures exact stderr length — record raw in verification evidence).

### 5.4 Output files

Four files written to `outputDir` (`BenchmarkIo::WriteBenchmarkReports`, atomic per-file writes via `WindowsFileSystem::WriteAtomic`; each file replaced atomically individually when `overwrite=true`):
1. `benchmark_report.json` — complete model including raw sample arrays.
2. `benchmark_summary.csv` — one row per scenario in `scenarios` array with flat summary columns (CSV header listed in §6.4).
3. `benchmark_report.md` — human-readable Markdown with environment table, semantics block, scenario summary table, and per-pass GPU mean timing table. Non-reference runs print this banner line directly under header block (`benchmark_io.cpp:646`):
   ```text
   > **Non-reference report**: not a complete Release full-matrix hardware run (Debug, smoke, WARP, or custom). Do not cite as full reference hardware benchmark results.
   ```
4. `environment.json` — object with keys `schemaVersion`, `kind`, `complete`, `referenceGrade`, `environment`, `measurement`, `config` (raw environment metadata, measurement block, and config block; `config` keys in retained full run are `mode`, `driverRequest`, `scenarioBudgetMs`, `expectedScenarioCount`, `completedScenarioCount`, and `scenarioIds` array of scenario ID strings in execution order).

`BenchmarkRunner` stops writing nothing to `outputDir` itself — I/O happens only in CLI `BenchmarkIo` after runner returns.

## 6. Benchmark Matrix, Synchronization, Sampling, and Report Schema

### 6.1 Matrices and scenario ordering

Matrix nesting order and loop bounds (`tools/benchmark/main.cpp:971-990`): `resolutions` array has exactly 2 entries in order `{1920, 1080}` then `{3840, 2160}`; loops nest in exact order `resolution` -> `CatalogPoolEntry` in `pool` -> `BloomMode` `{Classic, SoftHdr}` -> `StarSizeMode` `{Legacy, Angular}` (size innermost order `Legacy` then `Angular`, confirmed by retained IDs `classic_legacy`, `classic_angular`, `softhdr_legacy`, `softhdr_angular`). `pool` has 4 entries in `--full` and 2 entries in `--smoke` (`pool.reserve(cli.Full ? 4u : 2u)` and iteration over `pool`), so full matrix has `2 x 4 x 2 x 2 = 32` scenarios and smoke matrix has `2 x 2 x 2 x 2 = 16` scenarios — both at `1920x1080` and `3840x2160` resolutions.

Catalog pool keys used in full matrix:
- `proc50k` (50,000 stars), `proc100k` (100,000), `proc500k` (500,000): procedural recipes are `GenerationRecipe{}` defaults (`Seed = 12345`, `HeroCount = 128`, `AlgorithmVersion = 1`, `SchemaVersion = 1`) with **only `Count` overridden** (`50000`/`100000`/`500000`) — full 22 settings embedded in each scenario's JSON `"recipe"` block. Generated once per run per catalog key via synchronous `ProceduralCatalogGenerator::Generate` (`Catalog` snapshot stored in immutable `std::shared_ptr<const Catalog>`). `cpuGenerationTimeMs`/`Valid=true` filled from that one-time sync generation, `catalogLoadTimeMs` JSON `null`, `catalogLoadTimeValid = false`, `catalogSourcePath = null`, `catalogFileSizeBytes = 0`.
Smoke pool builds `proc50k` (`tools/benchmark/main.cpp:933` outside `if (cli.Full)`), skips `proc100k`/`proc500k` (`:940-954` inside `if (cli.Full)`), and builds `bundled400k` (`pool.push_back` after the full-only block), so smoke pool order is `[proc50k, bundled400k]` -> 16 scenarios.

All scenarios share fixed `Camera{}` (`Right (1,0,0)`, `Up (0,1,0)`, `Forward (0,0,1)`, `VerticalFovRadians = pi/3` (`verticalFovDegrees = 60.0` also recorded in JSON) and `RenderSettings{}` struct defaults with only `Bloom` and `SizeMode` overridden per scenario:
- `RenderSettings` defaults: `exposure = 3`, `sizeMode` overridden (`"Legacy"` or `"Angular"` string in JSON `renderSettings`), `angularSigma = 1.0` arcmin, `legacyPixelSigma = 0.5` px (unchanged in both size modes — JSON records both fields), `bloomThreshold = 0.08` linear, `bloomIntensity = 0.5` linear, `bloomMode` overridden (`"Classic"` or `"SoftHdr"` string in JSON), `tonemapping = "ACES"` (string `"ACES"`), `output = "Srgb"` (string `"Srgb"`), `extinctionPreview = 0`, `dimmingPreview = 0` — exact JSON key names in `renderSettings` block verified from real JSON: `exposure`, `sizeMode`, `angularSigma`, `legacyPixelSigma`, `bloomThreshold`, `bloomIntensity`, `bloomMode`, `tonemapping`, `output`, `extinctionPreview`, `dimmingPreview` (note lower-case `tonemapping` key in JSON vs C++ field `Tonemapping`).
- Offscreen caller RTV format: `DXGI_FORMAT_R8G8B8A8_UNORM` (matches generator swapchain format). No swapchain is created/presented (`vsync = false`).

Scenario ID string format: `<width>x<height>_<catalogKey>_<bloomLower>_<sizeLower>` where bloom `Classic -> classic`, `SoftHdr -> softhdr`, size `Legacy -> legacy`, `Angular -> angular` (verified IDs `1920x1080_proc50k_classic_legacy`, `..._softhdr_angular`, `3840x2160_bundled400k_classic_legacy` etc.). `label` is human-readable (`1920x1080 Procedural 50k Classic Legacy`, etc.).

Custom matrix (`--custom`): uses the exact same loop nesting `resolution -> catalog pool entry (canonical pool order filtered to --catalogs selection) -> bloom (canonical order Classic, SoftHdr filtered to --blooms) -> size mode (canonical order Legacy, Angular filtered to --sizes)`, `MakeScenario` construction, scenario ID/label format, `Camera{}`/`RenderSettings{}` defaults (only `Bloom`/`SizeMode` changed unless custom `--bloom-intensity` overrides Soft `BloomIntensity` as described above), offscreen `DXGI_FORMAT_R8G8B8A8_UNORM` RTV, `offscreen_flush_event_sync` strategy, and runner measurement/dedup/summary code. `mode` is `"custom"`, `expectedScenarioCount` equals selected combination count, and `referenceGrade` is always `false` (both because runner `metadata.Mode == "full"` fails for `"custom"` and because CLI explicitly clears `report.ReferenceGrade` before report write). `--driver warp` is supported with `--custom` (defaults `warmup=5`, `frames=30`, `budget-ms=30000` when not explicitly overridden). Pixel capture (`--capture-dir`) runs after timing/report write and never writes into `--output-dir` or modifies timing samples.

### 6.2 Offscreen synchronization strategy (`offscreen_flush_event_sync`)

Constants (`tools/benchmark/main.cpp:51-54`): `kEventRingSize = 8`, `kMaxFramesInFlight = 2`, strategy name `"offscreen_flush_event_sync"`, RTV format name `"DXGI_FORMAT_R8G8B8A8_UNORM"`.

- **Preallocated queries**: `BenchmarkNativeContext` preallocates an array of `8` `ID3D11Query` objects of type `D3D11_QUERY_EVENT` (`ComPtr` array `EventQueries`, `EventInFlight[8]`, `PendingOrder[8]` FIFO ring, `PendingHead`, `PendingCount`, `NextEventCursor`, `MaxEventWaitMs`). `Query` creation failures abort before run start. All `ComPtr` objects release via RAII on every exit path.
- **`SyncFn` per render iteration (`SyncScenarioNative`, `tools/benchmark/main.cpp:674-721`)**:
  1. Find next free event slot starting from `NextEventCursor` (invariant `PendingCount < kEventRingSize` maintained by step 5; fallback drains all events if no free slot found).
  2. `Context->End(EventQueries[freeSlot])`, mark `EventInFlight[freeSlot] = true`, push slot index into FIFO `PendingOrder` tail, increment `PendingCount`, advance `NextEventCursor`.
  3. Call `Context->Flush()` **once** per iteration (non-vsync flush — **no `Present` call**, offscreen RTV only).
  4. While `PendingCount > kMaxFramesInFlight` (`2`, so at most `2` GPU frames remain in flight): call `WaitEventBounded` on FIFO front slot (`GetData(query, nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH)` in loop with `std::this_thread::yield()` between polls until `S_OK` or `steady_clock` elapsed exceeds `MaxEventWaitMs`). On `S_OK` mark slot `EventInFlight = false`, advance `PendingHead`, decrement `PendingCount`. On `GetData` error (`!= S_OK` and `!= S_FALSE`) fail with `DeviceRemoved` (if reason/removal code indicates removal) or `RenderInitializationFailed` field `"eventQuery"` (`"D3D11 event query GetData failed during benchmark synchronization"`). On timeout fail with `RenderInitializationFailed` field `"sync"`, message `"Benchmark GPU event synchronization timeout"`.
  5. **After** sync loop (still inside `SyncFn` — therefore **outside** `cpuSubmitMs` clock window but **inside** `observedFrameIntervalMs`), clear caller offscreen RTV to black `{0,0,0,1}` via `ClearRenderTargetView` so next iteration's additive `Render` starts from clean black background (`tools/benchmark/main.cpp:716-719` — clear for next frame deliberately placed outside CPU submit measurement). First scenario background also cleared in `PrepareScenarioNative`.
- **`PrepareFn` outside measurement**: on scenario change (and first scenario), `PrepareScenarioNative` drains remaining event queries (`DrainAllEvents` with bounded wait), recreates offscreen target texture/RTV if target size differs from previous scenario (`ResizeTarget` on renderer called on size change too), re-uploads `SetCatalog` only when scenario's catalog `shared_ptr` pointer differs from `LastUploadedCatalog`, and clears RTV to black. All preparation happens before warmup and is not timed in `cpuSubmitMs`.
- **Warmup**: `WarmupFrames` iterations of `RenderFn` + `SyncFn` run before measured loop; failures here fail scenario (`"warmup render"`/`"warmup sync"` stage, `stopReason = "render_failed"`/`"sync_failed"`). After warmup, baseline `Stats_->Snapshot()` initializes `lastEvaluatedGpuSourceSeq` and `scenarioStartTime`/`prevIterationEnd` (`Clock_->Now()` anchor).
- **Drain on scenario change and end**: remaining in-flight events drained by next `PrepareFn` and a final `DrainAllEvents` after all scenarios before writing reports.

### 6.3 Loop termination, intervals, dedup, and stats math

- **`maxLoopIterations`** = `max(targetGpu, targetFrames) * 4 + 64` (`uint64` math, `BenchmarkRunner.cpp:185`). Per measured-phase loop iteration:
  - Before doing a render: if `loopIterations >= maxLoopIterations` loop exits (`while` condition).
  - Stop checks at loop top (`:265-275`): if `MeasuredIterations >= targetFrames` AND `GpuTotalSamplesMs.size() >= targetGpu` -> `stopReason = "complete"` and break. If `(prevIterationEnd - scenarioStartTime).count() > ScenarioBudgetMs` -> `stopReason = "scenario_time_budget_exceeded"` and break.
  - Clock calls (`IClock::Now()` — native `SystemClock` `steady_clock`, unit `MonotonicTimestamp = duration<double, milli>`):
    - `tBeforeRender = Clock_->Now()` -> `RenderFn` (solely `D3D11Renderer::Render` + error check) -> `tAfterRender = Clock_->Now()`
    - `SyncFn` -> `Stats_->Snapshot()` -> `tEnd = Clock_->Now()`
  - `intervalMs = (tEnd - prevIterationEnd).count()`, then `prevIterationEnd = tEnd`, `++loopIterations`.
  - Only while `MeasuredIterations < targetFrames` (first `MeasuredFrames` measured iterations — extra drain-only loop renders beyond `MeasuredFrames` add **no** interval/FPS/CPU-submit samples but their unique GPU samples still count!):
    - `cpuSubmitMs` accepted when finite and `>= 0.0` (`cpuSubmitSamplesMs` count can be `< targetFrames` only on negative/non-finite intervals, which would fail `cpuSubmitMs` count — `Complete` checks frame interval count specifically; note `cpuSubmitMs.Valid` also required? Check `res.Complete` formula below).
    - `intervalMs` accepted into `FrameIntervalSamplesMs` and `FpsSamples` (`1000/dt`) only when finite and `> 0.0`; otherwise `++InvalidFrameIntervalCount`.
    - `++MeasuredIterations`.
  - When loop exits after hitting `maxLoopIterations` without earlier stop: if measured counts already reached targets -> `"complete"`, else `"gpu_sample_budget_exhausted"` when frame intervals reached target but GPU samples did not, or `"iteration_budget_exhausted"` when frame intervals did not reach target (`BenchmarkRunner.cpp:348-358`). Other stop reasons set by failure paths: `"render_failed"`/`"sync_failed"` (prepare failure sets `"prepare_failed"`), `"scenario_time_budget_exceeded"`.
- **Scenario `complete` and post-check stop-reason refinement** (`BenchmarkRunner.cpp:393-428`):
  - `res.Complete` is true iff: `!failed`, `stopReason == "complete"`, `MeasuredIterations == targetFrames`, `GpuTotalSamplesMs.size() == targetGpu`, `GpuTotalMs.Count == targetGpu`, `FrameIntervalMs.Valid` (`count > 0` — check `ComputeSummary` `Valid` definition: `count > 0` — plus exact check `FrameIntervalMs.Count == targetFrames`), `InvalidFrameIntervalCount == 0`, `FrameIntervalMs.Count == targetFrames`, and `passesComplete` (for every pass `p`: if `ExpectedActive[p]` then `PassGpu[p].Valid` true else `PassGpuSamplesMs[p].Count == 0` — inactive pass must have **zero** collected samples!).
  - If loop stopped with `"complete"` but post-checks fail, `stopReason` is refined to `"pass_mask_incomplete"`, `"frame_interval_invalid"`, or `"gpu_sample_count_mismatch"` (`:413-425`). Scenario `cpuSubmitMs` `Count` is not an explicit `res.Complete` gate beyond `MeasuredIterations` (in normal runs `cpuSubmitMs.Count == MeasuredIterations == targetFrames` since all intervals finite — in retained full run all counts are `120`).
  - On failure, if `result.ErrorMessage` empty (scenario stopped by budget/incomplete without an explicit `Error`), runner appends an `Error` with message `<scenarioId>: benchmark scenario incomplete (<stopReason>)` and field `<scenarioId>` to `report.Errors` and adds scenario ID to `failedScenarioIds`.
- **Report-level `complete` and `referenceGrade`** (`BenchmarkRunner.cpp:460-467` + `main.cpp` final drain override):
  - `report.Complete` = `failedScenarioIds.empty() && scenarios.size() == expectedScenarioCount && completedScenarioCount == expectedScenarioCount` (and native CLI overrides `Complete = false`, `ReferenceGrade = false` if final drain fails).
  - `report.ReferenceGrade` = `!environment.isDebugBuild && environment.buildConfiguration != "Debug" && mode == "full" && environment.isHardware && report.Complete && expectedScenariosCount == 32` (`scenarios.size() == 32U` passed in matrix). Native CLI also forces `referenceGrade = false` on pre-scenario failures and for all `--custom` runs (`mode == "custom"` already makes the runner formula false, and CLI sets `report.ReferenceGrade = false` explicitly for `cli.Custom`). So only a complete, non-Debug `--full` hardware run with all 32 scenarios at requested targets has `referenceGrade: true`. Debug `--full`, all `--smoke` runs (both hardware and WARP), all `--custom` runs (including custom runs that select 32 standard combos on Release hardware), and all `--driver warp` runs are `referenceGrade: false`.
- **GPU snapshot dedup and cohort acceptance** (`BenchmarkRunner.cpp:312-341`):
  - Evaluated only when `snap.GpuTotalTimeValid && snap.GpuTimingsFrameSequence != 0`.
  - If `GpuTimingsFrameSequence <= lastEvaluatedGpuSourceSeq` (post-warmup baseline initialized from baseline snapshot `GpuTimingsFrameSequence`): increments `duplicateGpuSnapshotCount` and skips (retained/stale source IDs never double-counted).
  - Otherwise advances `lastEvaluatedGpuSourceSeq = GpuTimingsFrameSequence` immediately (evaluation cursor advances on evaluation) and increments `uniqueGpuSourceIdsEvaluated`.
  - Cohort valid iff `GpuTotalTimeMs` is finite `>= 0` AND for every `p` where `PassGpuTimeValid[p]` is true, `PassGpuTimeMs[p]` is finite `>= 0`. Invalid cohort increments `rejectedGpuSampleCount` and stores **no** partial samples. Valid cohort pushes `gpuTotalMs` and pushes into `passGpuMs[p]` only for indices `p` with `PassGpuTimeValid[p]` true (so Classic pass sample arrays `passGpuMs` have lengths `[N, 0, 0, 0, 0, N]`, SoftHdr `[N, N, N, N, N, N]` when all valid).
- **Statistics summary object** (`ComputeSummary`, `BenchmarkRunner.cpp:11-46`):
  - Fields in JSON: `count` (uint64 finite sample count), `valid` (`summary.Count > 0`), `min`, `mean`, `median`, `max` (doubles). `ComputeSummary` filters non-finite inputs into `clean` (`if (std::isfinite(v)) clean.push_back(v)`) and sets `count = clean.size()`, so `count` is number of finite samples and `valid` is `count > 0`. Mean uses `long double` accumulator sum divided by `count` then cast to double. When `count == 0` JSON writes `null` for `min`/`mean`/`median`/`max` and `valid: false`.
  - `median` is exact sorted order statistic: middle element for odd `count`, `a + (b - a) * 0.5` for even `count`. `fps` array holds per-interval `1000.0 / intervalMs` for each valid interval (so `fps.mean` is mean of per-interval FPS — generally higher than `1000/mean(dt)` by Jensen's inequality; retained scenario 0 has `fps.mean` ~`5360.84` vs `fpsFromMeanFrameIntervalMs` ~`5270.69`). `fpsFromMeanFrameIntervalMs` is `1000.0 / frameIntervalMs.mean` when `FpsFromMeanFrameIntervalValid` (`mean` finite and `> 0`, `BenchmarkRunner.cpp:368-372`) else JSON `null`.
  - `passGpu[p]` object fields (exact from JSON): `index` (`0..5`), `name` (`"StarSplat"`, `"BloomPrefilter"`, `"HorizontalBlur"`, `"VerticalBlur"`, `"Upscale"`, `"Composite"`), `expectedActive` (bool: true for StarSplat & Composite in Classic; for SoftHdr with `renderSettings.bloomIntensity > 0` true for StarSplat, BloomPrefilter, HorizontalBlur, VerticalBlur, Composite and false for `Upscale` (index 4); for SoftHdr with `renderSettings.bloomIntensity == 0` true only for StarSplat and Composite — `ExpectedPassActive`), `valid` (`expectedActive && stats.valid && stats.count == gpuTotalMs.count && gpuTotalMs.count > 0`), `sampleCount` (collected pass sample vector size — equals `stats.count`), and `stats` (same summary object shape as above).
  - `counts` object fields: `catalogStarCount`, `visibleStarCount` (from last valid stats snapshot observed during loop; `countsValid` bool — if `!res.CountsValid`, catalog count falls back to scenario catalog size), `targetWidth`, `targetHeight` (from snapshot or scenario dimensions fallback).

## 7. JSON, CSV, and Markdown Report Schema Reference

### 7.1 `benchmark_report.json` top-level keys

Top-level keys in order (`BuildReportJson`, `tools/benchmark/benchmark_io.cpp:518-580`, verified against retained JSON):
`schemaVersion`, `kind`, `complete`, `referenceGrade`, `mode`, `driverRequest`, `scenarioBudgetMs`, `expectedScenarioCount`, `completedScenarioCount`, `environment`, `measurement`, `failedScenarioIds`, `errors`, `scenarios`.

- `schemaVersion` = integer `1`, `kind` = string `"thestars-benchmark-report"`, `scenarioBudgetMs` = numeric ms (`30000` default full in retained JSON).
- `errors`: array of error objects with keys `code` (uint32 numeric `ErrorCode`), `message` (string), `field` (string or `null`), `platformCode` (integer or `null`); `failedScenarioIds` is array of scenario ID strings (`[]` on complete runs).

### 7.2 `environment` object keys

Exact 19 keys from retained `benchmark_report.json` `environment` object:
`executableName`, `executableVersion`, `buildConfiguration`, `isDebugBuild`, `compilerDescription`, `generatedUtcIso`, `osDescription`, `cpuName`, `cpuLogicalCores`, `gpuName`, `gpuVendorId`, `gpuDeviceId`, `gpuSubSysId`, `gpuDedicatedVideoMemoryBytes`, `gpuAdapterLuid`, `gpuDriverVersion`, `gpuDriverDate`, `driverType`, `isHardware`.

### 7.3 `measurement` object and scenario fields

`measurement` keys (13): `syncStrategy`, `eventRingSize`, `maxFramesInFlight`, `maxEventWaitMs`, `vsync`, `renderTargetFormat`, `dedupRule`, `frameIntervalDefinition`, `cpuSubmitDefinition`, `fpsDefinition`, `passSampleDefinition`, `cpuGenerationDefinition`, `medianDefinition`. The string values in a benchmark's own JSON literally state each definition (self-describing report — quoting them in generated `benchmark_report.md` too).

Scenario object keys (40 keys from retained JSON — full exact list):
`id`, `label`, `catalogKey`, `catalogDisplayName`, `catalogSourcePath`, `catalogFileSizeBytes`, `catalogStarCount`, `width`, `height`, `bloomMode`, `starSizeMode`, `warmupFrames`, `measuredFrames`, `targetGpuSamples`, `renderSettings`, `camera`, `recipe`, `cpuGenerationTimeMs`, `cpuGenerationTimeValid`, `catalogLoadTimeMs`, `catalogLoadTimeValid`, `complete`, `stopReason`, `errorMessage`, `warmupCompleted`, `measuredIterations`, `totalLoopIterations`, `invalidFrameIntervalCount`, `uniqueGpuSourceIdsEvaluated`, `rejectedGpuSampleCount`, `duplicateGpuSnapshotCount`, `counts`, `frameIntervalMs`, `fps`, `fpsFromMeanFrameIntervalMs`, `cpuSubmitMs`, `gpuTotalMs`, `passGpu`, `samples`.

`camera` JSON keys: `right`, `up`, `forward` (3-element arrays `[x,y,z]`), `verticalFovRadians`, `verticalFovDegrees`. `recipe` is a `{schemaVersion, algorithmVersion, settings}` object with all 22 `generation.*` keys in `settings` for procedural scenarios, and JSON `null` for `bundled400k` (verified `None` in retained JSON scenario `12` `recipe` field). `samples` object keys: `frameIntervalsMs`, `fps`, `cpuSubmitMs`, `gpuTotalMs` (1-D numeric arrays), and `passGpuMs` (**2-D array of 6 numeric arrays**, one per `RenderPass` index `0..5`, with zero-length arrays for inactive passes).

### 7.4 `benchmark_summary.csv` exact header

One header row + one row per scenario (`benchmark_summary.csv` line 1 verbatim — copy exact line into doc):

```text
scenario_id,label,catalog_key,width,height,bloom_mode,star_size_mode,complete,warmup_frames,measured_frames,measured_iterations,total_loop_iterations,target_gpu_samples,catalog_star_count,visible_star_count,cpu_generation_ms,cpu_generation_valid,catalog_load_ms,catalog_load_valid,frame_interval_count,frame_interval_min_ms,frame_interval_mean_ms,frame_interval_median_ms,frame_interval_max_ms,fps_mean,fps_from_mean_frame_ms,cpu_submit_count,cpu_submit_min_ms,cpu_submit_mean_ms,cpu_submit_median_ms,cpu_submit_max_ms,gpu_total_count,gpu_total_min_ms,gpu_total_mean_ms,gpu_total_median_ms,gpu_total_max_ms,rejected_gpu_samples,duplicate_gpu_snapshots,pass0_count,pass0_mean_ms,pass1_count,pass1_mean_ms,pass2_count,pass2_mean_ms,pass3_count,pass3_mean_ms,pass4_count,pass4_mean_ms,pass5_count,pass5_mean_ms
```

Null stats in CSV are written as **empty cells** (not `null` or `0`), and booleans are lowercase strings `true`/`false` (verified on retained CSV row for `1920x1080_proc50k_classic_legacy`: `complete = 'true'`, `cpu_generation_valid = 'true'`, `catalog_load_ms = ''` empty cell for its null load time, `catalog_load_valid = 'false'`).

### 7.5 `benchmark_report.md` sections

Sections in order: `# TheStars Benchmark Report` (metadata bullets + Non-reference banner when applicable), `## Environment`, `## Measurement and Synchronization Semantics`, `## Scenario Summary`, `## Per-Pass GPU Mean Timings (ms; n/a when inactive or invalid)` (`n/a` for inactive/invalid pass means in Markdown). Do not cite per-pass or scenario rows as reference-grade unless top-level `referenceGrade` is `true`.

## 8. Reference Environment and Retained C38 Hardware Measurements

Retained files in repository working tree (ignored build artifacts preserved across C40, do not overwrite casually — run your own benchmarks into a separate output directory or pass `--overwrite` deliberately if replacing them):
- `build/benchmarks/benchmark_report.json`
- `build/benchmarks/benchmark_summary.csv`
- `build/benchmarks/benchmark_report.md`
- `build/benchmarks/environment.json`
- `build/benchmarks/smoke/` (C38 hardware smoke report set): retained `benchmark_report.json` verified values — `mode = "smoke"`, `complete = true`, `referenceGrade = false`, `buildConfiguration = "Release"`, `driverType`/`driverRequest` hardware, `16` scenarios (first three IDs `1920x1080_proc50k_classic_legacy`, `1920x1080_proc50k_classic_angular`, `1920x1080_proc50k_softhdr_legacy`), `warmupFrames = 3`, `measuredFrames = 12`. C40 smoke verification runs use isolated temp `--output-dir`s so these retained files remain untouched.

Retained full run summary (verbatim fields from retained JSON):
- Generated UTC: `2026-12-25T22:37:32Z`
- Mode: `full`, `driverRequest`: `hardware`, `complete`: `true`, `referenceGrade`: `true`, `completedScenarioCount`: `32` of `expectedScenarioCount`: `32`, `scenarioBudgetMs`: `30000` (ms).
- Executable: `TheStarsBenchmark` version `0.1.0`, `buildConfiguration`: `Release`, `isDebugBuild`: `false`, compiler description `MSVC 1951 (195136248)` (MSVC `19.51.36248.0`).
- OS: `Windows 11 10.0.22631` (exact `osDescription`).
- CPU: `AMD Ryzen 5 3600 6-Core Processor` (`cpuLogicalCores = 12`).
- GPU: `AMD Radeon RX 6750 XT`, `driverType` = `hardware`, `isHardware` = `true`, `gpuVendorId`/`gpuDeviceId`/`gpuSubSysId` decimal integers `4098` / `29663` / `965022818` (= hex `0x1002` / `0x73df` / `0x39851462`), `gpuAdapterLuid` string `"00000000-00014ed9"`, GPU driver version `32.0.21045.29003`, driver date `11-17-2026`, dedicated VRAM `12837945344` bytes (~`11.96 GiB`).
- Measurement block values: `syncStrategy = "offscreen_flush_event_sync"`, `eventRingSize = 8`, `maxFramesInFlight = 2`, `maxEventWaitMs = 250` (hardware default `250.0` ms), `vsync = false`, `renderTargetFormat = "DXGI_FORMAT_R8G8B8A8_UNORM"`, `scenarioBudgetMs` = `30000` ms (verified from retained JSON top-level key).
- Every scenario in retained run had: `complete = true`, `stopReason = "complete"`, `measuredIterations = 120`, `totalLoopIterations = 120`, `frameIntervalMs.count = 120`, `fps.count = 120`, `cpuSubmitMs.count = 120`, `gpuTotalMs.count = 120`, `invalidFrameIntervalCount = 0`, `uniqueGpuSourceIdsEvaluated = 120`, `duplicateGpuSnapshotCount = 0`, `rejectedGpuSampleCount = 0`, and every `passGpu[p].valid == passGpu[p].expectedActive` (`valid` true exactly for active passes, with `count = 120`).

Measured catalog pool preparation times from retained run (once per catalog before scenarios, not per frame):

| Catalog key | Star count | Timing kind | Measured time (ms, exact from JSON rounded to 4 decimals) | Validity flags |
|---|---:|---|---:|---|
| `proc50k` | `50,000` | `cpuGenerationTimeMs` (sync `ProceduralCatalogGenerator::Generate` loop wall time on calling thread) | `180.5264` (`180.52639999985695`) | `cpuGenerationTimeValid=true`, `catalogLoadTimeMs=null` (`false`) |
| `proc100k` | `100,000` | same | `362.7364` (`362.7363999783993`) | `cpuGenerationTimeValid=true` |
| `proc500k` | `500,000` | same | `1930.1702` (`1930.1701999902725`) | `cpuGenerationTimeValid=true` |
| `bundled400k` | `400,000` | `catalogLoadTimeMs` (one-time STRC load of `hyg_v42_tycho2_400k.bin`) | `122.1090` (`122.1089999973774`) | `catalogLoadTimeValid=true`, `cpuGenerationTimeMs=null` (`cpuGenerationTimeValid=false`) |

Full 32-scenario reference summary (all values `mean` unless noted; computed from retained JSON fields — **reference hardware only, non-universal, offscreen non-vsync loop cadence, not interactive FPS**):

| Scenario ID | Catalog stars | Bloom | Size | Frame mean ms | Mean FPS (`1000/dt`) | `fpsFromMeanFrameIntervalMs` | CPU submit mean ms | GPU total mean ms | Visible stars |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|
| `1920x1080_proc50k_classic_legacy` | 50,000 | Classic | Legacy | 0.1897 | 5360.8 | 5270.7 | 0.0092 | 0.1249 | 8,370 |
| `1920x1080_proc50k_classic_angular` | 50,000 | Classic | Angular | 0.1835 | 5469.8 | 5448.5 | 0.0092 | 0.1173 | 8,370 |
| `1920x1080_proc50k_softhdr_legacy` | 50,000 | SoftHdr | Legacy | 0.2930 | 3421.5 | 3413.0 | 0.0121 | 0.2226 | 8,370 |
| `1920x1080_proc50k_softhdr_angular` | 50,000 | SoftHdr | Angular | 0.2917 | 3436.8 | 3428.4 | 0.0124 | 0.2206 | 8,370 |
| `1920x1080_proc100k_classic_legacy` | 100,000 | Classic | Legacy | 0.2399 | 4178.5 | 4168.1 | 0.0090 | 0.1729 | 16,652 |
| `1920x1080_proc100k_classic_angular` | 100,000 | Classic | Angular | 0.2437 | 4119.8 | 4102.7 | 0.0093 | 0.1747 | 16,652 |
| `1920x1080_proc100k_softhdr_legacy` | 100,000 | SoftHdr | Legacy | 0.3467 | 2888.1 | 2883.9 | 0.0122 | 0.2752 | 16,652 |
| `1920x1080_proc100k_softhdr_angular` | 100,000 | SoftHdr | Angular | 0.3484 | 2876.3 | 2870.4 | 0.0122 | 0.2763 | 16,652 |
| `1920x1080_proc500k_classic_legacy` | 500,000 | Classic | Legacy | 0.6796 | 1472.2 | 1471.6 | 0.0099 | 0.6046 | 83,182 |
| `1920x1080_proc500k_classic_angular` | 500,000 | Classic | Angular | 0.6778 | 1476.7 | 1475.4 | 0.0097 | 0.6057 | 83,182 |
| `1920x1080_proc500k_softhdr_legacy` | 500,000 | SoftHdr | Legacy | 0.7884 | 1269.0 | 1268.4 | 0.0126 | 0.7128 | 83,182 |
| `1920x1080_proc500k_softhdr_angular` | 500,000 | SoftHdr | Angular | 0.7888 | 1268.3 | 1267.8 | 0.0131 | 0.7130 | 83,182 |
| `1920x1080_bundled400k_classic_legacy` | 400,000 | Classic | Legacy | 0.5698 | 1757.2 | 1754.9 | 0.0097 | 0.4975 | 48,063 |
| `1920x1080_bundled400k_classic_angular` | 400,000 | Classic | Angular | 0.5664 | 1766.4 | 1765.4 | 0.0098 | 0.4963 | 48,063 |
| `1920x1080_bundled400k_softhdr_legacy` | 400,000 | SoftHdr | Legacy | 0.6736 | 1485.3 | 1484.6 | 0.0123 | 0.5999 | 48,063 |
| `1920x1080_bundled400k_softhdr_angular` | 400,000 | SoftHdr | Angular | 0.6734 | 1486.2 | 1485.0 | 0.0121 | 0.5995 | 48,063 |
| `3840x2160_proc50k_classic_legacy` | 50,000 | Classic | Legacy | 0.4028 | 2487.9 | 2482.5 | 0.0100 | 0.2921 | 8,361 |
| `3840x2160_proc50k_classic_angular` | 50,000 | Classic | Angular | 0.3984 | 2514.0 | 2510.3 | 0.0099 | 0.2922 | 8,362 |
| `3840x2160_proc50k_softhdr_legacy` | 50,000 | SoftHdr | Legacy | 0.7431 | 1346.1 | 1345.8 | 0.0121 | 0.6359 | 8,361 |
| `3840x2160_proc50k_softhdr_angular` | 50,000 | SoftHdr | Angular | 0.7466 | 1340.0 | 1339.4 | 0.0122 | 0.6360 | 8,362 |
| `3840x2160_proc100k_classic_legacy` | 100,000 | Classic | Legacy | 0.4506 | 2221.4 | 2219.3 | 0.0094 | 0.3469 | 16,629 |
| `3840x2160_proc100k_classic_angular` | 100,000 | Classic | Angular | 0.4519 | 2215.1 | 2213.0 | 0.0094 | 0.3470 | 16,631 |
| `3840x2160_proc100k_softhdr_legacy` | 100,000 | SoftHdr | Legacy | 0.8180 | 1233.7 | 1222.5 | 0.0122 | 0.6912 | 16,629 |
| `3840x2160_proc100k_softhdr_angular` | 100,000 | SoftHdr | Angular | 0.8027 | 1246.2 | 1245.8 | 0.0122 | 0.6917 | 16,631 |
| `3840x2160_proc500k_classic_legacy` | 500,000 | Classic | Legacy | 0.8911 | 1122.6 | 1122.2 | 0.0101 | 0.7797 | 83,053 |
| `3840x2160_proc500k_classic_angular` | 500,000 | Classic | Angular | 0.8881 | 1126.4 | 1126.0 | 0.0098 | 0.7794 | 83,063 |
| `3840x2160_proc500k_softhdr_legacy` | 500,000 | SoftHdr | Legacy | 1.2367 | 808.7 | 808.6 | 0.0130 | 1.1224 | 83,053 |
| `3840x2160_proc500k_softhdr_angular` | 500,000 | SoftHdr | Angular | 1.2679 | 791.4 | 788.7 | 0.0140 | 1.1353 | 83,063 |
| `3840x2160_bundled400k_classic_legacy` | 400,000 | Classic | Legacy | 0.7872 | 1271.1 | 1270.3 | 0.0097 | 0.6729 | 47,973 |
| `3840x2160_bundled400k_classic_angular` | 400,000 | Classic | Angular | 0.7892 | 1268.4 | 1267.2 | 0.0103 | 0.6730 | 47,987 |
| `3840x2160_bundled400k_softhdr_legacy` | 400,000 | SoftHdr | Legacy | 1.1601 | 862.8 | 862.0 | 0.0154 | 1.0270 | 47,973 |
| `3840x2160_bundled400k_softhdr_angular` | 400,000 | SoftHdr | Angular | 1.1963 | 846.4 | 835.9 | 0.0161 | 1.0324 | 47,987 |

### 8.1 Ordered-compaction A/B (2026-12-26, non-reference)

Deterministic prefix-sum/scatter compaction was compared with the direct four-vertex renderer on the AMD Ryzen 5 3600 / Radeon RX 6750 XT system above. The RealSky harness used five interleaved baseline/candidate process pairs at `2560x1440`, Classic bloom, 30 warmups and 180 GPU samples per configuration. Values below are means of per-process means; CPU submission is shown because the three added compute dispatches increase command-submission work by a few microseconds.

| Catalog / sizing | Star Splat before → after (ms) | Star Splat saved | GPU total before → after (ms) | CPU submit before → after (ms) |
|---|---:|---:|---:|---:|
| RealSky 109k / Legacy | 0.094962 → 0.020536 | 0.074427 (78.37%) | 0.257814 → 0.243941 | 0.013272 → 0.015559 |
| RealSky 109k / Angular | 0.088994 → 0.020043 | 0.068950 (77.48%) | 0.243174 → 0.241287 | 0.012528 → 0.015228 |
| Expanded 400k / Legacy | 0.310842 → 0.076781 | 0.234061 (75.30%) | 0.443144 → 0.236286 | 0.012134 → 0.012941 |
| Expanded 400k / Angular | 0.310398 → 0.076905 | 0.233494 (75.22%) | 0.449954 → 0.236174 | 0.011432 → 0.013310 |

The separate 36-scenario custom matrix (three direct and three candidate runs) measured mean Star Splat reduction `78.194%` (median `75.328%`, minimum `68.533%`), mean total GPU reduction `36.099%`, and mean frame-interval reduction `30.457%`. All candidate AMD repeats and WARP were bit-identical to direct-rendered reference pixels (`36/36` scenarios each). These are targeted non-reference measurements, not replacements for the retained C38 table above.

Interpretation guidance for readers:
1. **Do not cite `fps.mean` or `fpsFromMeanFrameIntervalMs` as interactive game/display FPS.** In offscreen loop with `maxFramesInFlight = 2` event sync and `Present` never called, CPU submits work without vsync presentation; the measured loop cadence (mean frame interval around fractions of a millisecond for lighter 1080p scenarios in retained table) measures offscreen submission throughput of this specific sync strategy and hardware/driver stack. Interactive generator window FPS is bounded by VSync (`Present(1, 0)` when `Vsync` true) and includes ImGui UI composition, dialog/panel work, and CPU visible-star counting/upload work between frames — compare `Frame Time` in Performance tab instead for interactive frame pacing.
2. **`fps.mean` vs `fpsFromMeanFrameIntervalMs`**: `fps` column's `mean` averages per-interval `1000/dt` values (sensitive to short intervals); `fpsFromMeanFrameIntervalMs` computes `1000 / mean(dt)`. For varying intervals, mean of reciprocals is higher (Jensen's inequality) — both are reported so you never have to guess which formula produced a number.
3. **`cpuSubmitMs` is CPU command-submission time only** (around `D3D11Renderer::Render` — excludes `SyncFn` event wait, next-frame RTV clear, and `Stats_->Snapshot()`). It does **not** measure GPU execution time. Compare it with `gpuTotalMs` (deferred GPU timestamp cohort means) and `frameIntervalMs` (end-to-end loop interval including sync).
4. **GPU timing cohorts and sample lag**: `GpuTimingsFrameSequence` dedup ensures a retained nonblocking GPU result is never counted twice (`duplicateGpuSnapshotCount` counts skipped retained snapshots; `uniqueGpuSourceIdsEvaluated` counts unique source IDs evaluated; `rejectedGpuSampleCount` counts rejected invalid cohorts). Pass `valid` requires `count == gpuTotalMs.count` for expected-active passes and zero samples for expected-inactive passes — partial pass attribution is flagged rather than mixed across frames.
5. **No cross-machine universal claims**: results depend on GPU model/VBIOS/driver version, CPU, Windows version/build, power/thermal state, background load, and driver overhead. Re-run on your target hardware with `--full --driver hardware` (Release build) to get `referenceGrade: true` reports and cite your own `environment` block. Debug builds, WARP runs, smoke runs, custom runs, and `--warmup`/`--frames` overridden runs that fail exact target counts have `referenceGrade: false` (note: overriding `--warmup` or `--frames` alone does not change the `ReferenceGrade` boolean formula in `BenchmarkRunner.cpp:462-468`, which checks Debug/mode/hardware/complete/32-count — however non-default `--frames`/`--warmup` values are recorded in scenario fields `warmupFrames`/`measuredFrames` so always check those alongside `referenceGrade` when comparing numbers). Use `--smoke` for quick correctness/regression checks, not cross-machine performance rankings.

## 9. Reproducing Commands Safely Without Overwriting Retained C38 Reports

Retained C38 reports live in `build/benchmarks/`. To reproduce **without** modifying them, pass a fresh `--output-dir` under a new temporary folder and omit `--overwrite` (or include `--overwrite` on your own new temp dir):

```bash
# Hardware smoke into a fresh temp directory (16 scenarios, non-reference):
SMOKE_DIR="$(mktemp -d)/benchmark-smoke"
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --driver hardware --output-dir "$SMOKE_DIR"
# Expected stdout pattern: TheStarsBenchmark complete: mode=smoke scenarios=16/16 referenceGrade=0 outputDir=<...>
python -c "import json,sys; d=json.load(open(sys.argv[1])); assert d['complete'] is True and d['referenceGrade'] is False" "$SMOKE_DIR/benchmark_report.json"

# WARP correctness smoke into a fresh temp directory (16 scenarios, non-reference):
WARP_DIR="$(mktemp -d)/benchmark-warp"
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --driver warp --output-dir "$WARP_DIR"

# Full 32-scenario hardware reference run into a fresh temp directory (takes minutes; budget 30 s/scenario cap):
FULL_DIR="$(mktemp -d)/benchmark-full"
./build/windows-msvc/Release/TheStarsBenchmark.exe --full --driver hardware --output-dir "$FULL_DIR"
```

Canonical commands that **do** write into `build/benchmarks` (documented for deliberate refresh of retained evidence with `--overwrite` — note `build/benchmarks/smoke` contains smoke reports so running `--full` into `build/benchmarks` only touches the 4 root files, while `--smoke --output-dir build/benchmarks/smoke` writes inside `smoke/`):

```bash
# Canonical short hardware smoke refresh (16 scenarios, default warmup=3, frames=12):
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --output-dir build/benchmarks/smoke --overwrite

# Canonical full 32-scenario reference hardware refresh (1080p/4K, 50k/100k/500k + bundled 400k):
./build/windows-msvc/Release/TheStarsBenchmark.exe --full --driver hardware --output-dir build/benchmarks --overwrite
```

C40 verification runs these smoke/full modes with isolated temporary `--output-dir` paths so the retained C38 `build/benchmarks` files stay byte- and mtime-identical (`IMPEDIMENTS.md` raw evidence).
