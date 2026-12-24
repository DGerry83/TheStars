# Chunk Contract: Procedural Catalog Generator

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C17
## Advances Milestone: M5

### Scope

- Implement complete deterministic CPU catalog generation from a validated `GenerationRecipe` without a graphics device.
- Integrate C14 PCG/sphere/integer hashes, C15 galactic density, and C16 stellar population/color functions.
- Generate hero and regular partitions, apply clustering/existence rules, assign stable procedural IDs/flags, populate complete legacy metadata, sort by magnitude, and validate the immutable result.
- Add repeated-process golden tests and boundary/failure tests. Do not add JSON persistence, worker threads, D3D11, or UI.

### Inputs (must exist before starting)

- C14 is committed in `b4b06d0`; C15 in `2958184`; C16 in `fed63c2`.
- Core canonical catalog/settings/validation contracts are complete.
- Source generation reference is `CinematicShaders/NativePlugin/src/StarfieldNative.cpp:2991-3478`, read-only.

### Outputs (must be created/changed)

- `include/TheStars/Core/ProceduralCatalogGenerator.h`
- `src/Core/Generation/ProceduralCatalogGenerator.cpp`
- `tests/Core.Tests/GenerationTests.cpp`
- No CMake source-list edits are needed because Core uses `CONFIGURE_DEPENDS`.

### Constraints

- Public API: `ProceduralCatalogGenerator::Generate(const GenerationRecipe&) -> Result<Catalog>` in `namespace TheStars`; optional settings overload only if it clearly delegates to the same recipe contract.
- Validate the complete recipe before work. Return `GenerationFailed`/validation errors without partial catalog publication.
- Use explicit PCG stream state for direction/acceptance decisions and C16 integer-hash draws for per-star properties. Same complete recipe plus algorithm version 1 produces identical canonical records across clean processes.
- Heroes use the approved hero magnitude/color/population rules and are generated before regular stars. Regular stars use galactic density, hierarchical clustering, and source existence-probability rejection.
- Use C15 `Evaluate` for directional density and C14 integer hashes for clustering. Fixed plane/bulge defaults apply. Cooperative worker cancellation belongs to M10, not this chunk.
- Preserve source attempt guards and reserve hero/regular partition behavior. Return the actual generated count rather than padding records.
- Procedural source IDs are sequential, origin `Procedural`; hero flags match the actual hero partition. CatalogId remains unassigned until Application publication.
- Metadata includes display name `Procedural Sky`, origin Procedural, read-only false, custom-name true, actual hero count, zero rotation, empty creation date, `TheStars` source name, algorithm-v1 source version, empty data license, generation seed, eight legacy generation parameters in C03 order, and recipe/algorithm version.
- Sort heroes and regular records separately by apparent magnitude. Validate the completed catalog with C04 before returning.
- No global mutable state, device dependency, file I/O, KSP/Unity, `sin` hashing, or third-party library.
- Do not commit; the implementation lead reviews, commits, and pushes.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Tests cover default generation, small valid boundaries, recipe mismatch/invalid settings, zero-result failure handling, hero/regular counts/flags/IDs, metadata generation fields, sorting, actual-count behavior under rejection-heavy settings, and canonical non-mutation.
- Same recipe produces byte/value-identical records and golden digest across clean processes; different seeds differ. Run Debug and Release golden comparisons.
- Include one default 50,000-star generation run and report actual count and elapsed time; do not claim hardware-independent timing.
- Run version scenarios and Core dependency audit; clean outputs/caches.
- These checks establish the complete generator consumed by C18's recipe/CLI integration.

### Rollback

- Revert only C17 public generator header, source, and `GenerationTests.cpp`.
