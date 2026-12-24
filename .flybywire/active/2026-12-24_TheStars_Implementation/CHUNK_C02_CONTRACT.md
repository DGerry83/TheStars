# Chunk Contract: Core Result and Math Values

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C02
## Advances Milestone: M2

### Scope

- Establish stable native `Error`, `ErrorCode`, `Result<T>`, `ValidationReport`, `Vector3`, `Color3`, and `EulerDegrees` contracts.
- Convert `TheStarsCore` from interface target to a concrete static library without adding external dependencies.
- Establish auto-discovered native Core test executables so later Core chunks do not edit shared CMake files.
- Add focused math/result tests and preserve existing smoke behavior.

### Inputs (must exist before starting)

- C01 frozen bootstrap evidence is complete.
- `CMakeLists.txt`, `tests/CMakeLists.txt`, `include/TheStars/Core/`, `src/Core/`, and `tests/Core.Tests/` exist.
- Approved design Sections 4, 5, 9, and 11; `CHUNK_MAP.md`; `INTEGRATION_CONTRACT.md`.
- `.flybywire/knowledge/ENVIRONMENT.md` supplies the actual build commands.

### Outputs (must be created/changed)

- `include/TheStars/Core/Result.h`
- `include/TheStars/Core/Error.h`
- `include/TheStars/Core/ValidationReport.h`
- `include/TheStars/Core/MathTypes.h`
- `include/TheStars/Core/Color.h`
- Minimal Core translation unit required by the concrete static target, limited to these values.
- `tests/Core.Tests/MathTests.cpp` with a standalone test entry point.
- Root/test CMake changes required for concrete Core and auto-discovered focused test targets.
- No settings, catalog, generation, renderer, or application feature implementation.

### Constraints

- Core uses only the C++20 standard library.
- Public expected failures return `Result<T>`; no exception-based expected-failure API.
- Math types use explicit field units and finite-value queries where appropriate.
- No global mutable state, third-party includes, platform includes, or renderer/application code.
- Preserve `TheStars::Core`, existing executable output, and install/export compatibility.
- Keep the change limited to C02-owned files and shared CMake files explicitly listed.
- Do not commit; the implementation lead reviews and commits the verified chunk.

### Verification

- Configure with `windows-msvc` and build `windows-msvc-debug` with zero errors.
- Run `ctest --preset windows-msvc-debug`; all existing and new tests pass.
- Run `TheStarsGenerator.exe --version`; output remains `TheStars Generator 0.1.0`.
- Focused tests cover successful result values, error propagation, vector operations/finite checks, color values, Euler units, and validation-report counts.
- Inspect target includes/links to confirm Core has no non-standard dependency.
- These checks advance M2 by establishing the shared contracts required by C03-C06.

### Rollback

- Revert only the C02 new public headers, Core translation unit, `MathTests.cpp`, and C02 changes to `CMakeLists.txt` / `tests/CMakeLists.txt`.
- Restore the interface Core target only if the concrete-target conversion cannot pass verification.
