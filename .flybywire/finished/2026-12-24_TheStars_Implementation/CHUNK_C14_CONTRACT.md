# Chunk Contract: Deterministic Random Sampling

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C14
## Advances Milestone: M5

### Scope

- Implement fixed-width deterministic PCG random values, integer hashing, and Marsaglia uniform-sphere sampling for generation algorithm version 1.
- Provide golden vectors and statistical invariants without depending on graphics, OS, or transcendental `sin` hashes.
- Do not implement galactic density, stellar population, full generation, or persistence.

### Inputs (must exist before starting)

- M4 and the user-testable HYG tools are complete at `a555d4a`.
- C02 math contracts and C05 generation settings exist.
- Core sources/tests auto-discover through CMake.

### Outputs (must be created/changed)

- `src/Core/Generation/PcgStream.h`
- `src/Core/Generation/PcgStream.cpp`
- `src/Core/Generation/IntegerHash.h`
- `src/Core/Generation/IntegerHash.cpp`
- `src/Core/Generation/SphereSampler.h`
- `src/Core/Generation/SphereSampler.cpp`
- `tests/Core.Tests/RandomTests.cpp`

### Constraints

- Use explicit fixed-width integer operations with defined overflow behavior. No mutable global state.
- `PcgStream` owns its cursor, exposes unsigned integers and floating values in [0,1], and uses a documented fixed seeding rule.
- Integer hash functions provide stable scalar/vector hashes used by new recipes; do not use `sin`, implementation-dependent random distributions, or hash containers for generation output.
- Marsaglia sampling accepts only finite random values and returns unit directions within tolerance. Rejection behavior is deterministic.
- Same seed/calls produce identical outputs across clean processes; different seeds produce different golden vectors.
- Core remains standard-library-only. No full generator or file output in this chunk.
- Do not commit; the implementation lead reviews, commits, and pushes.

### Verification

- Debug/Release builds with zero errors and full CTest.
- Independently pinned PCG/hash golden vectors, range/finite checks, seed isolation, uniform-sphere length/bounds, rejection behavior, and repeated-process equality.
- Basic distribution sanity covers all octants and avoids degenerate sampling; tests use fixed seeds rather than probabilistic flaky thresholds.
- Run version scenarios and Core dependency audit; clean temporary outputs/caches.

### Rollback

- Revert only C14 random/hash/sampler sources and `RandomTests.cpp`.
