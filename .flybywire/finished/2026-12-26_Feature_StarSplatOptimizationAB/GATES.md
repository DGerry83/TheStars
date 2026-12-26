# Frozen Acceptance Gates: Star Splat Optimization A/B Program
## Frozen At: 2026-12-26T07:49:05-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

GATES.md is frozen. Criteria and timestamp must not change after user approval. Verdict evidence is recorded separately in PROGRESS_LOG.md and AUDIT_REPORT.md.

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---|---|---|---|---|
| G1 | Current optimized baseline is characterized with retained same-driver timings and reference pixels before each candidate | Implementer | PENDING | Existing/current baseline manifests and repeat noise |
| G2 | S1-S3 each have isolated timing, pixel, visual, and regression results and an explicit accept/revert decision based on improvement beyond noise | Implementer / parent | PENDING | Per-experiment A/B evidence |
| G3 | S4 receives an evidence-based adopt/reject evaluation, with full A/B verification if implemented; added complexity is not introduced without measured justification | Implementer / parent | PENDING | Compaction decision and any runtime evidence |
| G4 | Accepted output preserves the intended image, with bit identity where practical and quantified/inspected numerical differences on AMD/WARP | Implementer / parent | PENDING | Pixel max/mean/RMS and inspected 1440p images |
| G5 | Main Debug/Release builds and full CTest pass; native state/lifetime/allocation, external consumer, package, and prior behavior checks pass | Implementer / parent | PENDING | Build/test/package audit |
| G6 | Rejected code is absent, accepted results are documented, final changes are committed/pushed, and quarter-resolution bloom remains outside scope | Parent | PENDING | Final diff/report/session closure |

## Session Verdict

- **Verdict**: PENDING
- **Reason**: Experiments have not begun.
