# Chunk Contract: Recipe JSON Persistence and Procedural CLI

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C18
## Advances Milestone: M5

### Scope

- Add nlohmann/json `v3.12.0` at immutable commit `55f93686c01528224f448c19128836e7df245f72` to Infrastructure only, with standard FetchContent offline/source override support.
- Implement complete versioned generation-recipe JSON read/write, schema/default assets, and recipe load/save use cases using C09 file abstractions.
- Add native `TheStarsGenerate` CLI using C17 generator plus C09 repository so users can generate and validate procedural catalogs.
- Add repository/use-case/CLI tests and user documentation. Do not add worker threads, D3D11, or Dear ImGui.

### Inputs (must exist before starting)

- C17 is committed in `7f9cfad`; deterministic `ProceduralCatalogGenerator::Generate` is public.
- C09 `IFileSystem`, `ICatalogRepository`, atomic writes, and Infrastructure target are available.
- C06 recipe validation and C05 descriptors/defaults are available.
- nlohmann/json release/commit has been resolved through GitHub API.

### Outputs (must be created/changed)

- `cmake/dependencies.cmake` with the immutable nlohmann/json source pin and acquisition function used by the build.
- `src/Application/Generation/IRecipeRepository.h`
- `src/Application/Generation/RecipeLoader.h/.cpp`
- `src/Application/Generation/RecipeSaver.h/.cpp`
- `src/Infrastructure/Persistence/JsonRecipeRepository.h/.cpp`
- `assets/config/recipe.schema.json`
- `assets/config/default.recipe.json`
- `tests/data/default.recipe.json`
- `tests/Application.Tests/RecipeTests.cpp`
- `tests/Infrastructure.Tests/JsonRepositoryTests.cpp`
- `tools/generate_catalog.cpp` implementing native `TheStarsGenerate`.
- Root/test/packaging CMake updates required by the dependency, tests, and executable.
- `tools/README.md` and root `README.md` with procedural user-test commands and offline dependency guidance.

### Constraints

- Recipe JSON root contains `schemaVersion`, `algorithmVersion`, and `settings`. The settings object contains every `generation.*` descriptor ID, including `generation.algorithmVersion`, with no omissions or unknown keys.
- Require schema version 1, algorithm version 1, matching recipe/settings algorithm values, and all complete generation fields. Reject malformed JSON, wrong types, unknown/missing fields, and non-finite/out-of-range values before publication/save.
- `JsonRecipeRepository` uses `IFileSystem` for all reads/writes and nlohmann/json only inside Infrastructure. RecipeLoader/Saver validate through C06 and return Core `Result` errors.
- nlohmann/json does not enter Core, Application public interfaces, or `TheStars::D3D11`. Pin the exact commit above; document `FETCHCONTENT_FULLY_DISCONNECTED` and `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` for offline/vendored builds.
- Native CLI syntax: `TheStarsGenerate <recipe.json> <output.bin> [--overwrite]`. Return 0 on success, 1 on runtime/generation/I/O failure, 2 on usage. Print actionable stderr errors and exact output path/count on success.
- CLI creates no parent directories, preserves existing output unless `--overwrite`, and uses validated atomic repository save.
- Generated output is deterministic for the same complete recipe and contains procedural/non-read-only metadata with all actual stars. Validate it through `tools/validate_catalog.py`.
- No global mutable state, KSP/Unity, game-specific code, network access during tests beyond the one pinned configure-time dependency acquisition, or UI/worker/D3D11 implementation.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Resource Checklist

- **Process-global state**: no process-global mutation; FetchContent changes build state only.
- **Hot-path allocation**: no per-frame code is introduced; JSON/generation/CLI allocations occur on explicit operations.
- **Resource symmetry**: file handles and temporary outputs use existing checked RAII/atomic-write contracts on every exit path.

### Verification

- Configure from a clean isolated build directory, acquire the exact pinned JSON commit, and build Debug/Release with zero errors.
- Run full CTest in both configurations, including JSON schema/default/golden round-trip, malformed/missing/unknown/type/version/range failures, atomic save failure preservation, and CLI generation tests.
- Run `TheStarsGenerate` with `assets/config/default.recipe.json` into `build/user_procedural.bin --overwrite`; validate the result with `tools/validate_catalog.py` and confirm 50,000 stars/128 heroes/procedural flags.
- Generate twice and compare deterministic SHA-256 across clean processes and configurations.
- Run version scenarios and Release install/external package consumer; inspect installed default recipe/schema/CLI and confirm Core/D3D11 dependency boundaries.
- Run documented user commands verbatim, then clean temporary outputs/caches.
- Completion closes M5 and supplies the procedural user-test checkpoint.

### Rollback

- Revert C18 recipe/CLI/dependency/CMake/docs/tests and remove generated outputs. Preserve C17 generator and all prior catalog tools.
