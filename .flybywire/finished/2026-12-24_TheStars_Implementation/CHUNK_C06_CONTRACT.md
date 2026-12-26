# Chunk Contract: Settings Validation

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C06
## Advances Milestone: M2

### Scope

- Implement public `GenerationSettingsValidator`, `RenderSettingsValidator`, and camera validation using C02/C05 contracts and immutable descriptors.
- Validate canonical numeric ranges, integer ranges, enum values, finite fields, recipe schema/algorithm consistency, magnitude hero separation, hero count <= count/4, camera FOV `(0, pi)`, and orthonormal camera basis with tolerance `1e-4`.
- Validate `ViewportCameraState` finite values and vertical FOV 20-100 degrees.
- Add focused boundary/cross-field tests; do not add generation, JSON, rendering, or UI.

### Inputs (must exist before starting)

- C05 is committed in `adecacd`; complete settings/camera/descriptor contracts are available.
- C02 result/error/validation-report contracts are available.
- Core sources/tests auto-discover through CMake; do not edit shared CMake or C04 files.

### Outputs (must be created/changed)

- `include/TheStars/Core/GenerationSettingsValidator.h`
- `include/TheStars/Core/RenderSettingsValidator.h`
- `src/Core/Generation/GenerationSettingsValidator.cpp`
- `src/Core/Rendering/RenderSettingsValidator.cpp`
- `tests/Core.Tests/SettingsTests.cpp`
- Public validator headers resolve the plan's previously unspecified header locations.

### Constraints

- Use only Core and the C++20 standard library.
- Return `ValidationReport` with stable field-specific errors; do not throw for invalid values.
- Use canonical descriptor bounds rather than UI bounds for API validation. Signed integer fields intentionally allow negative input to be rejected by validation.
- Require `MaxMagnitude > MinMagnitude + 1.17` and `16 <= HeroCount <= min(1024, Count/4)`.
- Require recipe `SchemaVersion == 1`, matching recipe/settings algorithm versions, and algorithm version 1.
- Validate all render enum underlying values through descriptors and all numeric fields through canonical bounds.
- Do not add generation, JSON, renderer, UI, global mutable state, or third-party dependencies.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Use isolated `build/c06-verify` for configure/build/CTest to avoid C04 build collisions.
- Build Debug with zero errors and run all tests, including every default, canonical-only count range, all boundaries, non-finite values, invalid enums/integers, recipe mismatches, cross-field failures, and valid/invalid camera bases.
- Run isolated version scenario and Core include audit; clean isolated outputs/caches.
- Parent will run combined Release/package verification after C04+C06.

### Rollback

- Revert only the two C06 public headers, two validator sources, and `SettingsTests.cpp`.
