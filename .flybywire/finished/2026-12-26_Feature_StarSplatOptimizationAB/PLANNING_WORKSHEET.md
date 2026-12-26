# Planning Worksheet: Star Splat Optimization A/B Program
## Date: 2026-12-26
## Type: Feature
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| Star draw instance | Catalog index | Direction, magnitude, color | Produces one quad and Gaussian contribution | Per catalog/frame |
| Star draw topology | Pipeline state | Four/six vertex IDs and corner mapping | Defines rasterized quad | Pipeline setting |
| GPU star layout | Record stride/field offsets | Upload direction, magnitude, color | Shared C++/HLSL contract | Per catalog upload |
| Visibility list | Frame/camera identity | Visible catalog indices and count | Optional S4 compaction output | Transient/preallocated |
| Experiment verdict | S1-S4 | Timing, pixels, accept/revert | Recorded in session | Persistent evidence |

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|---|---|---|
| `StarSplat.vert.hlsl` | Projects each star and emits its quad | Query |
| `StarSplat.pixel.hlsl` | Evaluates the Gaussian contribution | Query |
| `D3D11Renderer` | Owns catalog upload and render-pipeline state | Command |
| Benchmark/pixel tools | Produce repeatable same-driver evidence | Query |
| Experiment auditor | Applies frozen accept/revert criteria | Query |

### Step 3 — Data Flow

```text
[Catalog upload] --> [GPU star records] --> [Star projection/culling]
    --> [Quad topology] --> [Gaussian pixel shader] --> [Additive HDR target]

[Current baseline] + [One candidate] --> [Timing/pixel/regression comparison]
    --> [Accept or revert before next candidate]
```

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `D3D11Renderer` | Public D3D11 | Renderer | Generator/benchmark/external consumers | Stable rendering contract |
| C++/HLSL star layout | Infrastructure | Upload/shader | GPU draw | Explicit byte-level record contract |
| Benchmark/pixel harness | Tooling | Native/Python tools | Auditor | Repeatable A/B measurements |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure.
- [x] Application imports from Core only.
- [x] Infrastructure imports from Core and Application.
