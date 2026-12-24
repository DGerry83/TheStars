# Chunk Contract: Stellar Population and Color

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C16
## Advances Milestone: M5

### Scope

- Implement deterministic stellar temperature, spectral class, luminosity class, absolute/apparent magnitude relationship, distance estimate, blackbody color, and saturation functions for generation algorithm version 1.
- Preserve the source's useful population tables and formulas while replacing transcendental per-star hash variation with C14 integer hashes.
- Add focused golden/boundary/determinism tests. Do not implement galactic density or full catalog generation.

### Inputs (must exist before starting)

- C14 is committed in `b4b06d0`; PCG and integer-hash APIs are available.
- C15 is committed in `2958184`; density field is available but independent from this chunk.
- C02 color/math and C05 generation settings exist.
- Source reference: `CinematicShaders/NativePlugin/src/StarfieldNative.cpp` utility/population functions, read-only.

### Outputs (must be created/changed)

- `src/Core/Generation/BlackbodyColorMap.h/.cpp`
- `src/Core/Generation/CatalogColorizer.h/.cpp`
- `src/Core/Generation/StellarPopulationModel.h/.cpp`
- `tests/Core.Tests/StellarPopulationTests.cpp`

### Constraints

- Core standard library only; no global mutable state or `sin` hashing.
- Preserve source temperature-to-spectral boundaries, main-sequence/giant/supergiant absolute-magnitude tables, luminosity assignment rules, distance modulus, clamps, and blackbody algorithm.
- `CatalogColorizer` preserves the source saturation behavior, per-star variation, clipping guards, and 0.5–4 UI domain, but uses C14 `HashIndex`/integer hashes for per-star variation.
- Public functions accept explicit inputs and return values/results without mutating shared state. Invalid/non-finite inputs return deterministic errors or documented failure values; expected validation failures do not throw across the public Core API.
- Keep source Cinematic Shaders files unchanged.
- Do not commit; the implementation lead reviews, commits, and pushes.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Cover blackbody golden vectors against C11 Python, spectral/temperature boundaries, luminosity tables/assignment, distance-modulus values and clamps, saturation 0.5/1/4, per-star variation, non-finite/degenerate inputs, and clean-process golden equality.
- Run version scenarios and Core dependency audit; clean outputs/caches.
- These checks establish the population/color contract consumed by C17.

### Rollback

- Revert only C16 population/color sources and `StellarPopulationTests.cpp`.
