# Chunk Contract: Settings and Camera Contracts

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C05
## Advances Milestone: M2

### Scope

- Define complete `GenerationSettings`, `GenerationRecipe`, `RenderSettings`, `Camera`, `ViewportCameraState`, and `SettingDescriptor` value contracts in `namespace TheStars`.
- Encode every approved Section 9 default, range, unit, enum, and regeneration classification through immutable setting descriptors.
- Add focused default/descriptor/camera-value tests without implementing validators, generation, persistence, rendering, or UI.

### Inputs (must exist before starting)

- C02 is committed as `a42bf49`; result/error/math/color contracts are available.
- Core sources auto-discover through CMake `CONFIGURE_DEPENDS`; do not edit shared CMake files.
- Approved design Sections 4-6 and 9; C02 public headers; `CHUNK_MAP.md`; `INTEGRATION_CONTRACT.md`.

### Outputs (must be created/changed)

- `include/TheStars/Core/GenerationSettings.h`
- `include/TheStars/Core/RenderSettings.h`
- `include/TheStars/Core/Camera.h`
- `include/TheStars/Core/SettingDescriptor.h`
- `src/Core/Catalog/SettingDescriptor.cpp`
- Descriptor/default focused tests in a new `tests/Core.Tests/SettingsContractTests.cpp` (leave `SettingsTests.cpp` for C06).
- No other feature modules.

### Constraints

- Use only C02 and the C++20 standard library.
- Include every Section 9 generation and rendering value with the approved defaults; descriptors cover all UI-exposed numeric/boolean/enum settings.
- Preserve actual linear bloom values and documented UI mappings separately from display values.
- `Camera` uses orthonormal right/up/forward plus vertical FOV in radians. `ViewportCameraState` uses degrees.
- Angular and legacy pixel sigma fields coexist. Red-giant frequency is direct 0-1. No starfield enable setting exists.
- Setting descriptors are immutable/static data with no mutable global state.
- Do not add validators, JSON, generator UI, global services, or third-party dependencies.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Configure/build `windows-msvc-debug` with zero errors.
- Run full `ctest --preset windows-msvc-debug`; all existing and new tests pass.
- Focused tests enumerate descriptors and verify all approved defaults, ranges, units, enum defaults, regeneration flags, camera units, and no duplicate setting IDs.
- Run the Debug version scenario and inspect Core includes for dependency compliance.
- These checks advance M2 by providing the settings contracts required by C06 and later modules.

### Rollback

- Revert only the C05-owned new headers/source/test.
- Restore no earlier C02 APIs or build configuration.
