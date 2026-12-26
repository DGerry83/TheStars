# Investigation Log: Star Splat Optimization A/B Program
## Date: 2026-12-26
## Status: Scope Checked
## Type: Feature

### Scope

- Improve Star Splat performance using isolated measured experiments without meaningful image degradation.
- S1 four-vertex triangle strip; S2 reduce redundant hot-shader validation; S3 pack GPU star records; S4 evaluate GPU visibility compaction only if justified.
- Reuse the established 36-scenario AMD/WARP timing and pixel harness. Quarter-resolution bloom is explicitly shelved.

### Current Evidence

- Accepted Upscale fold and paired blur reduced Soft HDR cost; Star Splat is now the largest individual pass.
- Current shader emits six vertices per star. Compiled `StarSplat.vert.asm` uses about 177 instruction slots, including many repeated finite checks. Pixel shader uses about 20 slots.
- E3-E5 showed that moving uniform/rotation/flux calculations alone did not provide useful gains; do not repeat those experiments.
- E6 showed visible-count CPU cost is separately controlled. Do not mix it into Star Splat timing attribution.

### Risks

- Topology/rasterization differences, invalid/extreme-input behavior, C++/HLSL layout errors, compaction ordering and state restoration, measurement noise, and added resource lifetime complexity.
- **Change Risk Level**: High for shared renderer internals; each experiment is independently revertible.

### Candidate Policy

Accept only performance gains exceeding repeat noise with correct output and all regressions passing. Revert neutral or harmful candidates. S4 may be rejected without adoption if its measured/estimated benefit does not justify the complexity; record concrete evidence rather than skipping silently.
