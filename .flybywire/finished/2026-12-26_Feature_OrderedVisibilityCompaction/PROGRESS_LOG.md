# Progress Log: Ordered GPU Visibility Compaction

## 2026-12-26 — Phase 0/1

- Classified as Feature with abbreviated scope/risk check; prior S4 evidence establishes the atomic-order root cause.
- User approved implementation and allowed retention of useful verified gains below preliminary 35% targets.
- Chose three-pass deterministic prefix-sum/scatter; no public or persistent-format changes.
- Froze acceptance gates at 2026-12-26T12:24:54-05:00.
- Fresh baseline: three complete hardware custom runs, 8 scenarios each at 2560x1440 using proc100k and bundled400k, 20 warmup/120 measured frames with captures.

## Initial implementation and focused verification

- Added `Visibility`, `ScanBlocks`, and `Scatter` CS 5.0 entry points with 256 threads/group. Visibility writes source flags and inclusive local prefixes; block scan produces inclusive global block totals and four indirect words; scatter writes ascending original catalog indices.
- Indirect arguments use a 16-byte raw buffer with `DRAWINDIRECT_ARGS | ALLOW_RAW_VIEWS` and an `R32_TYPELESS` raw UAV. The initial structured+indirect combination returned `E_INVALIDARG`; the raw representation renders successfully without an extra copy.
- Added three checked compute-shader creations (21 Create factory calls total) and 11 per-catalog compaction creation calls (13 including catalog buffer/SRV). Empty catalogs allocate none.
- Expanded state scope and D3D11StateTests with non-null caller CS, CB0, SRV0, and five UAV slots; focused suite passed.
- Initial harness, static 1440p, one process per side (not final A/B):
  - RealSky Legacy: `0.091076 -> 0.023716 ms` Star Splat.
  - RealSky Angular: `0.080159 -> 0.026209 ms`.
  - 400k Legacy: `0.310408 -> 0.078614 ms`.
  - 400k Angular: `0.310280 -> 0.075078 ms`.
- Candidate custom 100k/400k AMD capture comparison: `8/8` bit-identical, max/mean/RMS byte differences all zero.
- Focused Release: Cubemap, GPU timer, native safety, resource, and state suites passed. Renderer gained 50 checks (506 total) and passed after correcting the synthetic test's behind-camera count formula to `count - (count + 1)/3`; no production change was needed for that correction.

## Matrix progress

- Candidate 100k/400k 1440p benchmark versus three-run direct baseline (one candidate repeat):
  - proc100k Classic Legacy Star Splat `0.064939 -> 0.011016 ms` (`83.0%` reduction); total GPU `0.195604 -> 0.130470 ms`.
  - proc100k SoftHdr Legacy `0.060375 -> 0.019009 ms` (`68.5%`); total GPU `0.253598 -> 0.206674 ms`.
  - bundled400k Classic Legacy `0.281282 -> 0.070028 ms` (`75.1%`); total GPU `0.405489 -> 0.209011 ms`.
  - bundled400k SoftHdr Legacy `0.280997 -> 0.065807 ms` (`76.6%`); total GPU `0.462922 -> 0.251081 ms`.
- Full AMD matrix repeats 1 and 2: each `36/36` bit-identical to retained direct S1 baseline, max/mean/RMS byte differences zero. Repeat 3 and WARP pending.
- Documentation audit: 10 tests passed; `git diff --check` passed.

## Correctness and performance result

- Full AMD matrix repeats 1, 2, and 3: each `36/36` scenarios bit-identical to direct S1 reference pixels; WARP `36/36` bit-identical. All max/mean/RMS byte differences are zero.
- Five interleaved baseline/candidate RealSky harness process pairs, 30 warmups and 180 samples/configuration at 2560x1440 Classic:

| Configuration | Star Splat direct -> ordered ms | Saved ms / % | GPU total direct -> ordered ms | CPU submit direct -> ordered ms |
|---|---:|---:|---:|---:|
| RealSky 109k Legacy | 0.094962 -> 0.020536 | 0.074427 / 78.37% | 0.257814 -> 0.243941 | 0.013272 -> 0.015559 |
| RealSky 109k Angular | 0.088994 -> 0.020043 | 0.068950 / 77.48% | 0.243174 -> 0.241287 | 0.012528 -> 0.015228 |
| Expanded 400k Legacy | 0.310842 -> 0.076781 | 0.234061 / 75.30% | 0.443144 -> 0.236286 | 0.012134 -> 0.012941 |
| Expanded 400k Angular | 0.310398 -> 0.076905 | 0.233494 / 75.22% | 0.449954 -> 0.236174 | 0.011432 -> 0.013310 |

- Full 36-scenario three-repeat A/B: Star Splat gain mean `78.194%`, median `75.328%`, range `68.533%..97.485%`; total GPU gain mean `36.099%`; frame-interval gain mean `30.457%`. CPU submit mean change `-12.536%` (more submission time), with target-case absolute increases shown above.
- Decision: ACCEPT. Gains exceed the preliminary 35% target in all matrix scenarios and exact-output gates pass.
- Raw reports are retained under `build/ordered-compaction/`; the RealSky harness source and preserved direct/candidate executables are there as build-only artifacts.

- Inspected candidate `2560x1440_proc500k_softhdr_legacy.png`: clean starfield with expected positions, PSFs, and bloom; its packed pixels are also bit-identical to the direct reference.
- Static audit: `git diff -- include` empty; no atomic append/direct-draw/compaction-readback tokens remain in the rejected S4 pattern; documentation audit passed after final performance notes.

## Full verification progress

- Release build and full CTest: `38/38` passed, total test time `116.01 s`; includes generator shell/folder smoke, exports, native safety, renderer/state/resource, cubemap, timers, Python, and both CLIs.
- Debug build passed. Debug CTest passed tests 1–37 including all affected suites; CLI benchmark is the final running test at this checkpoint.

- Final Debug CTest: `38/38` passed, total test time `227.70 s`. Release was `38/38` in `116.01 s`.
- Release MinimalD3D11 public-consumer run on hardware: loaded/rendered RealSky `109400` stars, `visibleStars=13392`, `stateRestored=1`, `countsValid=1`, and wrote the expected `8294454`-byte BMP under the build-only result directory.
- Session verdict: CONTINUE. Ready to archive, commit, and push.
