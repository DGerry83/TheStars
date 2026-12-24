# Chunk Contract: Catalog Invariant Validation

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C04
## Advances Milestone: M2

### Scope

- Implement `CatalogValidator` for canonical catalog/metadata/star invariants using C02/C03 contracts.
- Validate finite values, unit directions with tolerance `1e-4`, known spectral values, known flag bits, positive finite present distances/temperatures, non-negative colors, origin/source-ID uniqueness, hero-count consistency, finite 0-360 rotation, and supported origins.
- Accept empty catalogs and unassigned `CatalogId{0,0}` before Application publication.
- Add focused positive/negative tests; do not add file decoding or generation.

### Inputs (must exist before starting)

- C03 is committed in `adecacd`; canonical catalog headers are available.
- C02 result/error/validation-report contracts are available.
- Core sources/tests auto-discover through CMake; do not edit shared CMake or C06 files.

### Outputs (must be created/changed)

- `include/TheStars/Core/CatalogValidator.h`
- `src/Core/Catalog/CatalogValidator.cpp`
- `tests/Core.Tests/CatalogTests.cpp` extended with validation coverage.

### Constraints

- Use only Core and the C++20 standard library.
- Return `ValidationReport` with stable field-specific errors; do not throw for invalid data.
- Preserve raw 32-bit legacy spectral/flag values until validation so malformed data can be rejected explicitly.
- Do not mutate the catalog during validation.
- No repository, writer, generation, renderer, or settings-validator code.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Use isolated `build/c04-verify` for configure/build/CTest to avoid C06 build collisions.
- Build Debug with zero errors and run all tests, including catalog valid/empty cases and one focused rejection per invariant.
- Verify duplicate IDs, non-unit/non-finite directions, invalid distance/temperature/color, bad spectral/flags/origin/rotation, and hero-count mismatch produce field errors without mutation.
- Run isolated version scenario and Core include audit; clean isolated outputs/caches.
- Parent will run combined Release/package verification after C04+C06.

### Rollback

- Revert only `CatalogValidator.h/.cpp` and C04 additions to `CatalogTests.cpp`.
