# Frozen Acceptance Gates: Rendering Optimization A/B Program
## Frozen At: 2026-12-26T03:28:38-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

GATES.md is frozen. Criteria and timestamp must not change after user approval. Verdict evidence is recorded separately in PROGRESS_LOG.md and final audit/report files.

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---|---|---|---|---|
| G1 | Baseline timings and reference pixels are recorded at 1080p, 2560×1440, and 4K for representative catalogs/modes with enough repeated samples to characterize run-to-run noise | Implementer | PENDING | Baseline JSON/images and repeat spread |
| G2 | Every E1–E7 experiment has an isolated before/after result including affected-pass and total timing, CPU impact where relevant, and an explicit accept/revert decision based on a gain exceeding measured noise | Implementer / parent | PENDING | Per-experiment A/B table |
| G3 | Accepted changes preserve the intended image: intended-exact paths are bit-identical where practical, numerical differences are quantified on WARP/hardware, and all retained image sets pass visual inspection without meaningful degradation | Implementer / parent | PENDING | Pixel max/mean/RMS metrics and inspected images |
| G4 | Full Debug/Release builds and CTest pass; renderer state, native lifetime, zero steady allocation, catalog/export/session/dialog behavior, and external consumer remain valid | Implementer / parent | PENDING | Build/test/native/package results |
| G5 | Rejected candidates are reverted, accepted changes and measurement semantics are documented, no unreviewed visual-tradeoff candidate is silently accepted, and final source is committed/pushed | Parent | PENDING | Diff/changelog/final report |

## Session Verdict

- **Verdict**: PENDING
- **Reason**: Experiments have not begun.
