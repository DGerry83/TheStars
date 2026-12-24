# Chunk Contract: Canonical Catalog Records

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C03
## Advances Milestone: M2

### Scope

- Define immutable canonical `Catalog`, `CatalogMetadata`, `CatalogId`, `StarRecord`, `SourceRecordId`, `CatalogOrigin`, `SpectralType`, and `StarFlags` contracts in `namespace TheStars`.
- Preserve the approved source fields, origin-qualified identity, legacy Hipparcos/hero mapping inputs, and explicit units from the design.
- Add focused catalog construction/accessor tests without implementing validation, file I/O, generation, or rendering.

### Inputs (must exist before starting)

- C02 is committed as `a42bf49`; its result/error/math/color contracts are available.
- Core sources auto-discover through CMake `CONFIGURE_DEPENDS`; do not edit shared CMake files.
- Approved design Sections 4-5 and 9; C02 public headers; `CHUNK_MAP.md`; `INTEGRATION_CONTRACT.md`.

### Outputs (must be created/changed)

- `include/TheStars/Core/Catalog.h`
- `include/TheStars/Core/CatalogMetadata.h`
- `include/TheStars/Core/StarRecord.h`
- `src/Core/Catalog/Catalog.cpp`
- `tests/Core.Tests/CatalogTests.cpp`
- No other feature modules.

### Constraints

- Use only C02 and the C++20 standard library.
- A published catalog exposes read-only records/metadata; mutable assembly, if needed, is confined to a clearly separate builder input before publication.
- `SourceRecordId` contains `CatalogOrigin` plus `uint64` value. Legacy zero-HIP mapping is deterministic and documented in the public contract.
- `StarRecord` uses apparent visual magnitude, parsecs, Kelvin, linear RGB, and `Vector3` direction.
- Preserve exact 32-bit legacy values when mapping through import/export later; C03 defines canonical values rather than packed disk layout.
- No validator, repository, global mutable state, procedural algorithm, or D3D11 type.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Configure/build `windows-msvc-debug` with zero errors.
- Run full `ctest --preset windows-msvc-debug`; all existing and new tests pass.
- Focused tests cover IDs/origins, record fields, metadata/defaults, catalog ownership, read-only access, empty catalogs, and deterministic source-ID equality.
- Run the Debug version scenario and inspect Core includes for dependency compliance.
- These checks advance M2 by providing the canonical records required by C04 and all catalog consumers.

### Rollback

- Revert only the five C03-owned new files and any C03 test changes.
- Restore no earlier C02 APIs or build configuration.
