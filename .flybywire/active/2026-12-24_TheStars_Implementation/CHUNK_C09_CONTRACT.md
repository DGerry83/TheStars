# Chunk Contract: Catalog/File Repositories

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C09
## Advances Milestone: M3

### Scope

- Define Application `IFileSystem` and `ICatalogRepository` contracts using Core result/catalog values.
- Implement `WindowsFileSystem` checked reads, existence, enumeration, and same-directory atomic replacement with overwrite protection.
- Implement `StrcCatalogRepository` using C08 reader/writer and the file-system abstraction.
- Add repository/file-system success and failure tests. Do not add catalog application use cases or JSON repositories.

### Inputs (must exist before starting)

- C08 is committed in `f3b2190`; native codec and Infrastructure test discovery are available.
- Core catalog/result/validator contracts are stable.
- `TheStarsInfrastructure` currently links Core; Application is an interface target ready for interfaces.

### Outputs (must be created/changed)

- `src/Application/Persistence/IFileSystem.h`
- `src/Application/Catalog/ICatalogRepository.h`
- `src/Infrastructure/Persistence/WindowsFileSystem.h/.cpp`
- `src/Infrastructure/Catalog/StrcCatalogRepository.h/.cpp`
- `tests/Infrastructure.Tests/StrcRepositoryTests.cpp`
- Minimal CMake target/link/include updates required by Application abstractions. Keep `TheStars::D3D11` independent.

### Constraints

- `IFileSystem` provides complete byte reads, atomic writes, extension enumeration, and existence queries with `Result` errors.
- Atomic writes use a same-directory temporary file, checked write/flush/close, overwrite policy, atomic replacement where supported, and cleanup on every failure path.
- `ICatalogRepository` supports load, save, metadata read, and catalog enumeration. Invalid catalog files return errors on direct load/metadata; enumeration skips invalid candidates without changing active state.
- Repositories validate native codec results and preserve path/platform errors. Full canonical validation/publication belongs to C10.
- No global mutable state, process-current-directory changes, registry changes, environment changes, fixed source paths, KSP/Unity types, or third-party libraries.
- `TheStarsInfrastructure` may link TheStarsApplication to implement its interfaces; `TheStars::D3D11` must remain Core-only plus D3D11.
- Do not commit; the implementation lead reviews and commits.

### Native / Resource Checklist

- **Process-global state**: no process-global mutation is permitted.
- **Hot-path allocation**: no per-frame code is introduced; file operations allocate only on explicit I/O calls.
- **Resource symmetry**: every file handle/temporary path closes or cleans up on success and every early failure; replacement does not destroy the previous file until the new complete file is ready.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Tests load all C07 fixtures through the repository, round-trip v6, enumerate valid/mixed folders, read metadata, and return path errors for missing/malformed files.
- Verify atomic overwrite/no-overwrite, read/write failures, temporary cleanup, previous-file preservation, and no leaked handles.
- Verify Core and `TheStars::D3D11` dependency boundaries.
- Run version scenarios and Release install/external consumer because shared targets change.
- Clean temporary outputs and Python caches.

### Rollback

- Revert only C09 interfaces, WindowsFileSystem, StrcCatalogRepository, repository tests, and C09 CMake linkage/include changes.
- Preserve C08 codec and C07 fixtures.
