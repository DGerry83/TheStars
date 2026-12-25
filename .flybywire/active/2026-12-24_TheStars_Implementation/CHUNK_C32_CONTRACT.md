# Chunk Contract: Settings and Session Persistence

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C32
## Advances Milestone: M9

### Scope

- Define Application `ApplicationSettings` and `SessionState` values, settings/session repository interfaces, and loader/saver use cases.
- Implement nlohmann-backed JSON settings/session repositories using C09 atomic file I/O and C18 patterns.
- Add default settings and settings/session schemas, previous-session values, and focused use-case/repository tests.
- Do not add the generator view or worker generation.

### Inputs (must exist before starting)

- C29 is committed in `4ad1c6a`; shell is available.
- C05/C06/C18 supply settings, recipes, validation, and JSON dependency patterns.
- C09 supplies `IFileSystem` and atomic writes.

### Outputs (must be created/changed)

- Application settings/session state, interfaces, loader/saver files under `src/Application/Settings/` and `src/Application/Session/`.
- `src/Infrastructure/Persistence/JsonSettingsRepository.h/.cpp`
- `src/Infrastructure/Persistence/JsonSessionRepository.h/.cpp`
- `assets/config/default_settings.json`, `settings.schema.json`, `session.schema.json`
- `tests/Application.Tests/SessionTests.cpp`
- `tests/Infrastructure.Tests/SettingsSessionRepositoryTests.cpp` or focused additions to existing JSON tests.
- Minimal CMake test support without changing public Core/D3D11 targets.

### Constraints

- Settings persist export defaults, UI scale, vsync, GPU timing preference, and window preferences under `%APPDATA%/TheStars/settings.json` when wired by C34.
- Session persists viewport camera, active catalog path, render settings, complete generation recipe, schema version, and algorithm version under `session.json`.
- Use strict JSON root types/keys, version checks, finite numbers, canonical validation, and documented defaults for optional application/window preferences. Unknown newer versions fail without overwrite.
- Recipe settings remain complete and use C18's exact 22 generation IDs. Session recipes use the same contract.
- All reads/writes use `IFileSystem` and atomic replacement. Invalid data preserves the previous file and active state.
- nlohmann/json remains confined to Infrastructure `.cpp`; Application/Core/D3D11 public interfaces contain no JSON library types.
- No global mutable state, registry, environment mutation, or UI code. Reading `%APPDATA%` belongs to path composition, not global mutation.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Resource Checklist

- **Process-global state**: no global OS mutations; settings/session paths are explicit values.
- **Hot-path allocation**: persistence runs only on startup/clean exit/explicit action.
- **Resource symmetry**: all file/JSON resources use checked RAII and atomic cleanup on every path.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Tests cover default values, complete round-trips, all settings/session fields, camera/recipe/render validation, missing optional defaults, unknown versions/keys/types, invalid paths, and atomic failure preservation.
- Verify application tests use no Infrastructure and repository tests preserve prior files/no temp files.
- Run version scenarios, Release install checks for schemas/default assets, and dependency audits.
- Clean temporary outputs/caches and preserve existing images.

### Rollback

- Revert C32 settings/session interfaces, repositories, schemas, tests, and CMake changes. Preserve C18 recipe behavior.
