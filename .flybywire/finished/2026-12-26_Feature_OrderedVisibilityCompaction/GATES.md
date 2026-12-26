# Frozen Acceptance Gates: Ordered GPU Visibility Compaction

## Frozen At: 2026-12-26T12:24:54-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

GATES.md is frozen.

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---|---|---|---|---|
| G1 | Fresh pre-change 1440p reports include three complete 100k/400k hardware repeats and captured reference pixels; actual RealSky 109k is measured with the same renderer harness before/after | Implementer | PENDING | build/ordered-compaction reports |
| G2 | Ordered compaction produces bit-identical float/RGBA output to direct rendering, stable repeats/instances/exports/cubemaps/timer states, on AMD and WARP with no tolerance relaxation | Implementer | PENDING | Focused suites and pixel comparisons |
| G3 | Scatter preserves original catalog order for empty, partial, all-visible, workgroup-boundary, and large catalogs without CPU readback or steady-state allocation | Implementer | PENDING | Compute/render tests and allocation checks |
| G4 | Caller D3D11 state is restored and Create/SetCatalog failure/device-removal paths publish no partial resources or leaks | Implementer | PENDING | Native safety/state/resource suites |
| G5 | Record absolute and percentage Star Splat, total GPU, frame, and CPU-submit A/B effects for 109k/400k; retain only a correct useful improvement beyond repeat noise, with preliminary 35% targets treated as nonbinding per user | Implementer | PENDING | Interleaved and matrix measurements |
| G6 | Public APIs/catalog formats remain unchanged; focused and full Debug/Release verification passes, current docs/changelog match retained behavior, and verified results are committed/pushed | Auditor | PENDING | Diff, tests, docs, commit |

## Session Verdict

- **Verdict**: PENDING
