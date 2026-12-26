# Architecture Contract: Rendering Optimization A/B Program
## Date: 2026-12-26
## Type: Feature
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Feature Scope

- Add explicit 1440p-capable benchmark controls without changing the established standard full-matrix semantics.
- Execute E1–E7 independently with baseline timing/image evidence and accept only measured improvements with acceptable output.
- Preserve current public behavior except documented performance-policy improvements and intentionally folded/inactive pass reporting.

### Structural Invariants

- Caller-owned D3D11 objects, state restoration, device-loss latching, and zero steady-state renderer allocation remain intact.
- Shader CPU/HLSL constants have one checked layout and compile warning-free with `fxc /WX /O3`.
- Catalog rotation is applied exactly once across upload/render/export; original catalog records/IDs remain unchanged.
- Pixel outputs are compared on WARP and hardware. Numerical differences are measured rather than presumed absent.
- Existing statistics source-frame IDs remain unique. Inactive/unsupported/invalid passes are never reported as measured zero-cost work.
- Visible-count changes have explicit validity/staleness semantics and preserve existing external behavior unless a new opt-in policy is selected.
- Benchmark output documents offscreen non-vsync behavior and actual build/settings.
- One experiment per commit where practical; rejected experiments leave no production scaffolding.

### Files to Modify

| Area | Change Type | Invariants Applied | Risk Level |
|---|---|---|---|
| `shaders/SoftComposite.hlsl`, `BlurX/Y.hlsl`, `StarSplat.vert.hlsl`, layout/build metadata | Modify per accepted experiment | Checked sampling/layout and image comparison | High |
| `src/Infrastructure/Rendering/D3D11/` | Modify per accepted experiment | State, lifetime, zero allocation, upload correctness | High |
| Public renderer/statistics headers | Minimal additions for controls/validity | Source compatibility preferred; pre-1.0 changes documented | High |
| `tools/benchmark/`, tests, docs | Add controls, A/B evidence, regressions | Reproducible isolated outputs | Medium |
| Feature-session artifacts | Add/update | Raw results and frozen-gate evidence | Low |

### Fix Strategy

- **Approach**: Establish baseline; apply one isolated candidate; measure and compare; accept or revert before the next.
- **Rollback Strategy**: Each candidate has an isolated source revert and retained before/after metrics. No catalog/schema migration.
- **Similar Code Search**: Audit all pass masks, render/export paths, shader constants, catalog upload/users, visible-count consumers, and benchmark report validity after accepted changes.

### Migration Strategy

No persisted catalog/recipe/session migration is intended. Any pre-1.0 public addition is documented in integration/performance docs and changelog.

### Sub-Agent Scopes

Sequential implementation scopes share renderer files and therefore do not run in parallel. The parent controls experiment order, rulings, final audit, commits, and pushes.
