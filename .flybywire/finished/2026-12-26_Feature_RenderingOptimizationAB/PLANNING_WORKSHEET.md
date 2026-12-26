# Planning Worksheet: Rendering Optimization A/B Program
## Date: 2026-12-26
## Type: Feature
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| Optimization experiment | E1–E7 | Baseline/variant, timings, pixel metrics, verdict | One isolated production change | Transient |
| Benchmark scenario | Stable scenario ID | Catalog, camera, dimensions, render settings, warmup/measured frames | Produces timing and image samples | Transient |
| `RenderStatistics` snapshot | Source frame sequence | Validity, counts, frame/GPU/per-pass values | Consumed by UI/benchmark | Latest retained snapshot |
| GPU star upload | Catalog pointer/version | Direction, flux/color, metadata rotation | Rebuilt only on catalog change | Persistent until replacement |
| Optimization verdict | Experiment ID | Accept/revert, noise threshold, evidence | Recorded in progress/report | Persistent documentation |

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|---|---|---|
| `D3D11Renderer` | Executes the current image-equivalent rendering pipeline | Command |
| `D3D11GpuTimer` | Measures deferred complete GPU timing sets | Query |
| `BenchmarkRunner` | Produces bounded deduplicated scenario measurements | Query |
| Benchmark CLI | Selects explicit dimensions and report outputs | Command |
| Pixel comparison | Measures baseline/variant output differences without interpreting visual quality mechanically | Query |
| Experiment auditor | Applies accept/revert rules using timing and image evidence | Query |

### Step 3 — Data Flow

```text
[Fixed scenario] --> [Baseline renderer] --> [Timing samples + reference pixels]
                         |
                         v
                 [One isolated variant]
                         |
                         v
[Same scenario] --> [Variant renderer] --> [Timing samples + candidate pixels]
                         |
                         v
       [Noise-aware timing verdict + pixel metrics + visual inspection]
                         |
              [Accept and test] or [Revert]
```

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `D3D11Renderer` public API | Public D3D11 | Renderer | Generator/benchmark/external consumers | Caller-owned rendering and statistics |
| `IRenderStatisticsSource` | Application | Infrastructure adapter | BenchmarkRunner | Framework-neutral latest statistics |
| Benchmark callbacks | Application | Native benchmark harness | BenchmarkRunner | Checked render/sync execution |
| Pixel/image comparison | Test/tooling | Experiment harness | Auditor | Baseline/variant evidence |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure.
- [x] Application imports from Core only.
- [x] Infrastructure imports from Core and Application.
