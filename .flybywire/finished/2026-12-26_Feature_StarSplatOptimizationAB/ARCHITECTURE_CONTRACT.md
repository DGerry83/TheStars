# Architecture Contract: Star Splat Optimization A/B Program
## Date: 2026-12-26
## Type: Feature
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Feature Scope

- S1: produce the same quad with four vertices using triangle-strip topology.
- S2: remove or hoist redundant hot-shader validation while preserving documented input/error behavior.
- S3: reduce GPU record bandwidth with a checked packed rendering layout.
- S4: evaluate GPU visibility compaction/indirect drawing only after S1-S3 evidence justifies its complexity.
- Preserve all accepted E1/E2/E6/E7 work. No bloom-resolution option in this session.

### Structural Invariants

- Same projected quad, Gaussian profile, color/flux, rotation, additive blending, and caller-visible output unless a numerical difference is measured and visually reviewed.
- Caller state restoration, zero steady allocation, device-loss latching, export suppression, and external API compatibility remain intact.
- CPU/HLSL layouts are explicit and tested. Invalid/extreme records retain defined behavior.
- No process-global mutable state or per-frame resource allocation is introduced.
- Compute compaction, if tested, has bounded preallocated storage and does not silently change additive ordering without measuring the result.
- Every candidate gets an accept/revert verdict and independent revert path.

### Files to Modify

| Area | Change Type | Invariants Applied | Risk Level |
|---|---|---|---|
| StarSplat HLSL and D3D11 renderer | Modify per accepted experiment | Projection/output/state/lifetime | High |
| Rendering/native tests | Modify/add focused regressions | Topology/layout/failure/output correctness | High |
| Existing optimization tooling/docs | Reuse and update as needed | Same-driver A/B and accurate evidence | Medium |
| Feature-session artifacts | Add/update | Raw evidence and audit | Low |

### Fix Strategy

- Establish current optimized baseline before each experiment.
- Apply one candidate, measure all 36 scenarios on AMD with 3 repeats and WARP coverage, compare actual caller pixels, inspect 1440p images, run full tests, and accept/revert.
- S4 requires a written benefit/complexity decision after S1-S3. If implemented, it receives the same full A/B treatment; if not, its rejection records the evidence.

### Migration Strategy

No catalog, recipe, session, or public API migration. Internal GPU layouts may change only with synchronized HLSL/C++ tests.

### Sub-Agent Scopes

Sequential experiments share renderer files and do not run in parallel. Parent controls rulings, commits, final audit, and session closure.
