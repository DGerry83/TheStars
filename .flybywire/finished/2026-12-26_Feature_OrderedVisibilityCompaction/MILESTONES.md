# Milestones: Ordered GPU Visibility Compaction

| # | Milestone | Verification | Success Criteria |
|---|---|---|---|
| 1 | Direct baseline and frozen design | Three hardware runs plus retained pixels | Baseline reports complete; design/gates recorded |
| 2 | Ordered pipeline builds | Release shader/C++ compilation and resource probes | Three CS entries compile; indirect/UAV resources valid |
| 3 | Exact correctness | Focused tests, AMD/WARP captures, repeated exports/renders | Zero pixel/float differences and deterministic indices |
| 4 | Performance decision | Interleaved 109k/400k and matrix A/B | Absolute ms, percentages, noise, and CPU effects recorded |
| 5 | Regression and integration audit | Focused then full Debug/Release tests and generator smoke | All gates pass or candidate reverted with evidence |
