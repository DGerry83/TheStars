# Chunk Contract: Galactic Density Field

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C15
## Advances Milestone: M5

### Scope

- Implement deterministic directional galactic density for algorithm version 1 using the approved disc, band, bulge, softness, and noise settings.
- Use explicit math and integer-based value noise/FBM compatible with C14 hashing, with fixed default plane normal `(0,1,0)` and bulge center `(1,0,0)`.
- Add focused boundary/golden/determinism tests. Do not implement random sampling, stellar population, full generation, or persistence.

### Inputs (must exist before starting)

- M4 is complete at `a555d4a`.
- C02 math and C05 generation settings are available.
- C14 integer-hash interface is being established in parallel. If its exact interface is needed, consume only the locked contract in `INTEGRATION_CONTRACT.md` and coordinate through the parent; do not edit C14 files.

### Outputs (must be created/changed)

- `src/Core/Generation/GalacticDensityField.h`
- `src/Core/Generation/GalacticDensityField.cpp`
- `tests/Core.Tests/GalacticDensityTests.cpp`

### Constraints

- Use the source CPU density structure as reference: flatness early-out, disc/base/core density, projected bulge, softness, FBM noise, and additive contributions.
- Integer hash/noise behavior must be deterministic and free of `sin` hashing. The exact C14 hash API may be finalized through Phase 0 ruling before implementation.
- Handle zero/non-finite normals, projected-center degeneracy, zero-width/height inputs, and extreme values through documented deterministic guards; public settings validation remains C06.
- Default plane normal and bulge center are explicit named constants. No global mutable state or platform/third-party dependency.
- Do not commit; the implementation lead reviews, commits, and pushes.

### Verification

- Use isolated `build/c15-verify` for Debug configure/build/CTest to avoid parallel C14 build collisions.
- Test flatness early-out, disc/band values, bulge center/edge/falloff, softness/noise bounds, fixed plane orientation, invalid/degenerate inputs, and golden vectors.
- Repeat golden vectors in clean processes; run version scenario and Core dependency audit.
- Clean isolated outputs and Python caches. Parent runs combined Debug/Release verification after C14+C15.

### Rollback

- Revert only C15 density source/header and `GalacticDensityTests.cpp`.
