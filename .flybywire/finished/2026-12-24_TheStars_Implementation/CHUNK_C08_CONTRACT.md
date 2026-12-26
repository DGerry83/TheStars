# Chunk Contract: Native STRC Codec

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C08
## Advances Milestone: M3

### Scope

- Implement checked native `STRC` v4-v6 decoding and canonical v6 encoding using C03 canonical records and C07 golden fixtures.
- Preserve all disk-representable metadata, including the IMP-C03B generation seed, eight generation parameters, and custom-name flag.
- Map source IDs, zero/unknown distances, hero flags, spectral values, rotations, UTF-8 strings, and explicit little-endian fields without native-struct dumping.
- Add native golden/negative/round-trip tests. Do not add repositories or application use cases.

### Inputs (must exist before starting)

- C07 is committed in `ac7e71f`; Python codec and `tests/data/minimal_v4.bin`, `minimal_v5.bin`, `minimal_v6.bin` exist.
- IMP-C03B is resolved in `a959d39`; `CatalogMetadata` contains all disk-representable fields.
- M2 validators and Core value contracts remain green.

### Outputs (must be created/changed)

- `src/Infrastructure/Catalog/StrcConstants.h`
- `src/Infrastructure/Catalog/StrcReader.h`
- `src/Infrastructure/Catalog/StrcReader.cpp`
- `src/Infrastructure/Catalog/StrcWriter.h`
- `src/Infrastructure/Catalog/StrcWriter.cpp`
- `tests/Infrastructure.Tests/StrcCodecTests.cpp`
- Minimal shared CMake changes needed for an Infrastructure codec target and auto-discovered Infrastructure tests. Preserve `TheStars::D3D11` independence from this codec.

### Constraints

- Use Core plus the C++20 standard library. No Windows-specific API is needed for byte codec tests.
- Suggested public-to-Infrastructure API: `StrcReader::Decode(span<byte>, optional source/path) -> Result<Catalog>` and `StrcWriter::Encode(const Catalog&) -> Result<vector<byte>>`; exact names may be clarified during mandatory disagreement review.
- Header magic `0x53545243`; header 256 bytes; record 48 bytes; versions 4/5/6 only; v4 name offset 52/date 116; v5/v6 rotation 52/name 64/date 128.
- Header masks: v4/v5 `0x3`; v6 `0x7`. v6 writer preserves ReadOnly/HasCustomName and derives IsProcedural from canonical origin.
- Records use little-endian signed 32-bit HIP, float32 distance, signed spectral, uint32 flag bit pattern, direction, apparent magnitude, RGB, temperature.
- Decode maps zero distance to `nullopt`; zero HIP to C03 bit-63 ordinal identity; origin is Procedural if the v6 procedural flag is set, otherwise Hyg.
- Reject bad magic/version/flags/counts, truncation/trailing bytes, invalid UTF-8, non-finite or out-of-range values, invalid spectral/flags, non-unit directions, and hero-count mismatch before returning a catalog. Duplicate raw disk HIPs are handled by full catalog validation in C09, not rejected solely by byte decoding.
- Writer validates canonical values before encoding and never silently truncates strings. Name maximum 63 UTF-8 bytes; date maximum 31.
- No global mutable state, native packed-struct I/O, fixed source-repository paths, or third-party dependency.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Configure/build Debug and Release with zero errors; run full CTest in both configurations.
- Native tests consume all three shared fixtures, verify independent offsets/values/metadata, and round-trip v6 byte-exactly.
- Cover v4/v5 to canonical v6 rebase, zero-HIP/unknown-distance mappings, empty catalog, malformed/truncated/trailing/invalid UTF-8/non-finite/non-unit/invalid enum/flags/count cases.
- Verify no D3D11, generator, Python, Windows, or third-party dependency enters Core or `TheStars::D3D11`.
- Run version scenarios and a Release install/external consumer check because shared CMake/public packages change.
- Clean temporary install/consumer directories and Python caches.
- These checks advance M3 by proving native compatibility with the shared golden contract.

### Rollback

- Revert only C08 codec files, `StrcCodecTests.cpp`, and C08-owned CMake changes.
- Preserve C07 fixtures and IMP-C03B metadata fields.
