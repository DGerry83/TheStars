# Investigation Log: Rendering Optimization A/B Program
## Date: 2026-12-26
## Status: Scope Checked
## Type: Feature

### Symptom / Scope Profile

- **Goal**: Improve real-time starfield performance, especially 1440p Soft HDR, using measured A/B experiments without meaningful image degradation.
- **Current Evidence**: Fixed-camera AMD benchmark reports show a large resolution-dependent Soft HDR cost; the current 31-tap blur and full-resolution Upscale copy are concrete targets. Repeated vertex math and camera-triggered visible counting are separate GPU/CPU targets.
- **User Authorization**: Proceed with A/B testing all listed candidates and retain performance enhancements.
- **Boundaries**: One change at a time; no universal FPS claims; no visual tradeoff accepted solely from timing; no unrelated runtime redesign.

### Scope / Risk Check

- **Experiments**: E1 fold Upscale into Composite; E2 paired bilinear blur taps; E3 per-frame FOV/sigma/exposure precompute; E4 upload-time catalog rotation; E5 upload-time magnitude-to-flux; E6 optional/rate-limited visible-star counting; E7 zero-intensity Soft bloom fast path.
- **Baseline**: 1080p, 2560×1440, and 4K; representative 50k/400k/500k catalogs; Classic and Soft HDR; Legacy and Angular where relevant.
- **Risks**: Pixel differences from floating-point/filtering changes, stale statistics semantics, public test seam compatibility, shader layout drift, measurement noise, and hidden upload-time regressions.
- **Change Risk Level**: High because shared renderer/HLSL/public statistics are touched, but each experiment is independently revertible.

### Fix / Feature Candidates

- Each E1–E7 is an independent candidate with baseline, timing, pixel, visual, and regression evidence. Rejected candidates are reverted.
- Quarter-resolution bloom, changed Gaussian profiles, alternate bloom models, and brightness-dependent quad sizing are not silently included in this image-preserving program; they require separate visual-review scope if pursued later.
