# Milestones: Star Splat Optimization A/B Program
## Date: 2026-12-26
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

| # | Milestone | Components | Verification | Success Criteria | Gate |
|---|---|---|---|---|---|
| 1 | Four-vertex strip | StarSplat VS/topology/draw | Timing, pixels, full tests | S1 accepted or reverted with evidence | G1-G2/G4-G5 |
| 2 | Validation reduction | Hot-shader guards and input contracts | Timing, extreme inputs, full tests | S2 accepted or reverted with evidence | G2/G4-G5 |
| 3 | Packed records | Upload layout/HLSL reader | Bandwidth/timing, layout, full tests | S3 accepted or reverted with evidence | G2/G4-G5 |
| 4 | Compaction decision | GPU culling/indirect option | Benefit/complexity analysis and optional A/B | S4 decision recorded; no unjustified adoption | G3 |
| 5 | Final audit | Main runtime/packages/docs | Cumulative diff, full tests, package smoke | All gates PASS; session closed | G5-G6 |
