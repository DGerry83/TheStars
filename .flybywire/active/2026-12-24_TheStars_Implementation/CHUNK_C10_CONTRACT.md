# Chunk Contract: Catalog Application Use Cases

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C10
## Advances Milestone: M3

### Scope

- Convert `TheStarsApplication` from interface scaffolding to a concrete static library with build-only internal includes.
- Implement `CatalogIdentityFactory`, `CatalogLoader`, `CatalogSaver`, `CatalogBrowser`, and `CatalogPublisher` against C09 repository interfaces.
- Publish validated immutable catalog snapshots while preserving the previous active snapshot on every failure.
- Add application tests with in-memory repository substitutes. Do not add concrete infrastructure, JSON, generation, rendering, or UI.

### Inputs (must exist before starting)

- C09 is committed in `b9cc184`; repository/file-system contracts and native validation are available.
- C02-C06 Core contracts and validators are complete.
- Root CMake currently has interface Application and concrete Infrastructure targets.

### Outputs (must be created/changed)

- `src/Application/Catalog/CatalogIdentityFactory.h/.cpp`
- `src/Application/Catalog/CatalogLoader.h/.cpp`
- `src/Application/Catalog/CatalogSaver.h/.cpp`
- `src/Application/Catalog/CatalogBrowser.h/.cpp`
- `src/Application/Catalog/CatalogPublisher.h/.cpp`
- `tests/Application.Tests/CatalogUseCaseTests.cpp`
- Minimal CMake changes for concrete Application and auto-discovered Application tests; preserve exported target compatibility.

### Constraints

- Application depends on Core and its own abstractions only; no Infrastructure include is permitted.
- `CatalogLoader` delegates validated reads to `ICatalogRepository`, assigns an identity when needed, and publishes only on success.
- `CatalogSaver` performs explicit repository saves with overwrite policy and does not mutate active state.
- `CatalogBrowser` returns path-sorted metadata entries from the repository.
- `CatalogPublisher` owns `std::shared_ptr<const Catalog>` snapshots, validates before publication, and exposes immutable read snapshots. Publication assignment is atomic or otherwise explicitly serialized; no global mutable state.
- `CatalogIdentityFactory` assigns nonzero IDs without static mutable counters. ID generation is separate from deterministic star generation and need not affect catalog content.
- Existing active snapshots remain unchanged after load/validation/publication failure.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Application tests cover successful load/save/browse/publish, empty catalogs, ID assignment/preservation, immutable snapshot access, repeated publication, and repository/validation failure preserving the previous snapshot.
- Audit that Application contains no Infrastructure/Windows/D3D/ImGui/JSON dependency.
- Run version scenarios and Release install/external consumer, including `TheStars::Application` linking, because target scaffolding changes.
- Clean temporary outputs and Python caches.
- Completion of this chunk closes M3 and unblocks HYG conversion in M4.

### Rollback

- Revert only C10 application files/tests and C10 CMake changes; restore the interface Application target if conversion cannot pass verification.
- Preserve C09 concrete repositories and all Core contracts.
