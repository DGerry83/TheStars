# Milestones: Rendering Optimization A/B Program
## Date: 2026-12-26
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

| # | Milestone | Components | Verification | Success Criteria | Chunk Group |
|---|---|---|---|---|---|
| 1 | Reproducible baseline | 1440p benchmark controls, fixed scenarios, reference images/timings | Repeated baseline runs and image capture | Baseline noise and pixel references recorded | G1 |
| 2 | Soft HDR structural savings | E1 Upscale fold, E2 paired blur | Per-pass/total timing and pixels | Accepted only when gain exceeds noise without meaningful visual regression | G2-G4 |
| 3 | Star math savings | E3 frame precompute, E4 rotation upload, E5 flux upload | Star Splat timing, upload time, pixels | Accepted independently by measured benefit | G2-G4 |
| 4 | CPU/policy savings | E6 visible count, E7 zero-bloom fast path | Moving-camera CPU, policy validity, zero-bloom output | Correct statistics and exact applicable output | G2-G4 |
| 5 | Final audit | Full tests, external consumer, package smoke, docs/report | All frozen gates and prior regressions | No unresolved FAIL; accepted changes committed | G4-G5 |
