# Chunk Contract: GPU Timing and Performance View

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C37
## Advances Milestone: M11

### Scope

- Implement instance-owned D3D11 timestamp profiling for total GPU time and the six declared render passes, with deferred nonblocking readback and disjoint handling.
- Populate frame time/FPS and existing public `RenderStatistics` validity flags; provide explicit profiling enable/reset behavior for the generator.
- Complete the Performance tab using existing C31 strings and add a framework-neutral Application statistics-source boundary suitable for C38 benchmarks.
- Add deterministic timer/unit/runtime tests and real hardware/WARP validation. Do not begin benchmark scenarios, native fault-injection audit, or release documentation chunks.

### Inputs (must exist before starting)

- C36 and subsequent user-reported fixes are committed through `5b9acda`; interactive generator and 34-test Debug/Release suites pass.
- `include/TheStars/D3D11/RenderStatistics.h` defines `RenderPass`, total/per-pass timing values, validity flags, frame values, counts, and geometry.
- `D3D11Renderer` has a fixed pass sequence, scoped state restoration, zero steady-state allocation, and latched device removal.
- C34/C36 Performance view already displays valid timing fields and the GPU-timing preference.

### Outputs (must be created/changed)

- `src/Infrastructure/Rendering/D3D11/D3D11GpuTimer.h/.cpp`
- `src/Application/Performance/IRenderStatisticsSource.h` and any framework-neutral snapshot values required by its contract
- Minimal renderer, public statistics API, Composition, Performance view, and tests updates
- `tests/Infrastructure.Tests/` timer/renderer coverage and focused Application boundary tests if needed
- `IMPEDIMENTS.md` Phase 0 disagreements and raw evidence

### Required Behavior

- Timestamp the actual fixed pass sequence: StarSplat, BloomPrefilter, HorizontalBlur, VerticalBlur, Upscale, Composite. Classic mode marks inactive Soft passes invalid/zero; Soft mode uses the applicable declared passes. GPU total measures the complete renderer pass interval.
- Use D3D11 timestamp + timestamp-disjoint queries correctly. Never spin or block waiting for GPU results. Preallocate a bounded in-flight ring; if saturated, skip new timing collection rather than allocating or stalling.
- Publish only complete valid timing sets. Disjoint frames, incomplete results, inactive passes, disabled profiling, and unavailable support leave corresponding validity flags false or the previous valid snapshot clearly identified; no fabricated zero timings.
- Preserve renderer output, native state restoration, error/device-removal behavior, and zero steady-state allocations. Query failures return checked errors or disable timing without corrupting rendering; real device removal still latches.
- Frame time uses a monotonic clock between successful owner-thread `Render` calls, with first frame invalid and FPS derived only from positive finite frame time. Document exactly what this renderer-local frame interval measures.
- Public D3D11 consumers can query the latest statistics without Application dependencies. Any profiling enable/reset additions must preserve existing callers and have deterministic semantics.
- Application `IRenderStatisticsSource` must not require D3D11/Windows/ImGui headers. Supply a framework-neutral snapshot mapping suitable for C38; avoid duplicating values without a documented adapter.
- The generator preference controls actual GPU timing collection, not only visibility. Performance UI shows valid frame/FPS/GPU/per-pass values, existing CPU generation latency and counts, and implements the existing `performance.reset` action if present. No claims when values are invalid.
- All D3D11 calls and timer access remain on the renderer owner thread. No process-global mutable state.

### Native / Hot-Path Checklist

- **Process-global state**: none; query objects and clock state are renderer-instance-owned.
- **Hot-path allocation**: bounded query/ring resources created up front; zero allocations during steady Render/GetStatistics/UI projection beyond existing documented view projection.
- **Resource symmetry**: query COM references released on all paths; Begin/End and active-pass scopes balanced on success/failure; device removal and destruction require no result drain.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Unit/runtime tests cover first-frame invalidity, deferred results, ring saturation, disjoint frames, disabled/reset behavior, Classic/Soft pass masks, incomplete results, query failure, device removal, resource rollback, state restoration, and zero steady-state allocations.
- Use controllable query/clock seams for deterministic tests; do not inject real GPU resets. Real WARP validation may report unsupported/disjoint timing without fabricated values.
- Run a real hardware interactive Performance session if available, record adapter and raw timing/validity evidence, and capture an inspected Performance tab image under ignored `build/generator-validation/` if useful.
- Verify prior catalog images, rotated export, generation, session, folder dialogs, and public external consumer remain valid.
- Record raw timing values and limitations for C38; do not produce the C38 benchmark report yet.
- Clean temporary outputs/caches and preserve existing artifacts. Do not commit or push; the implementation lead reviews, commits, and pushes.

### Rollback

- Remove the timer/statistics-source additions and restore renderer/Composition/view/tests to the prior checkpoint. No shader/catalog/schema migration is involved.
