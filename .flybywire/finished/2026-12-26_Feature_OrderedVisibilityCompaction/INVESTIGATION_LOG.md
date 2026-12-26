# Investigation Log: Ordered GPU Visibility Compaction

## Date: 2026-12-26
## Status: Scope Checked
## Type: Feature

### Symptom / Scope Profile

- **Goal**: Recover the large Star Splat saving demonstrated by rejected S4 without its frame-to-frame output variation.
- **Conditions**: D3D11 Shader Model 5.0, current 48-byte catalog/GPU records, existing public renderer API.
- **Success criteria**: Deterministic catalog-order compaction, bit-identical output, native safety, and measured millisecond GPU/CPU impact for 109k RealSky and 400k expanded catalogs.
- **User acceptance direction**: Useful verified gains may be retained even below the preliminary 35% targets.

### Prior Evidence

- S3 28-byte packing was bit-identical but performance-neutral and is outside scope.
- S4 atomic append produced about 82.9% mean Star Splat reduction but varying append order changed additive floating-point blend order and broke six test suites.
- Root cause and candidate policy are established in `.flybywire/finished/2026-12-26_Feature_StarSplatOptimizationAB/`.

### Risk Assessment

- **Corruption risk**: No persistent data changes.
- **Change risk**: High, confined to D3D11 renderer internals, compute shaders, and native tests.
- **Candidate 1**: Multi-pass prefix-sum/scatter; deterministic and linear work, with extra dispatches.
- **Candidate 2**: Append then sort; rejected for greater algorithmic work and complexity.
- **Candidate 3**: CPU culling/upload; rejected as the primary path because per-frame CPU work and readback/upload semantics conflict with the optimization goal.
