# Chunk Contract: Generator Presenter and State Projection

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C33
## Advances Milestone: M9

### Scope

- Define read-only `GeneratorViewState` and `GeneratorStateView` projection for catalog, rendering, generation, export, camera, jobs, notifications, and status values.
- Implement `GeneratorPresenter` to coordinate existing catalog/recipe/settings/session/export use cases through Application interfaces.
- Add presenter tests with in-memory substitutes. Do not add Dear ImGui drawing, Win32 dialogs, or worker threads.

### Inputs (must exist before starting)

- C30-C32 are committed in `684be44`; input, strings/style, and persistence contracts are complete.
- C10 catalog use cases, C17 generator, C18 recipes, and C28 export coordinator are available.
- Approved design state machines and Section 6/7 UX behavior apply.

### Outputs (must be created/changed)

- `src/Application/Generator/GeneratorViewState.h`
- `src/Application/Generator/GeneratorPresenter.h/.cpp`
- `src/Application/Generator/GeneratorStateView.h/.cpp`
- `src/Application/Generator/IFileDialog.h`
- `tests/Application.Tests/PresenterTests.cpp`
- No platform/ImGui/D3D11/JSON-library dependencies in Application code.

### Constraints

- Presenter owns explicit catalog `Empty/Loading/Ready/Error`, generation `Idle/Pending/Running`, and export `Idle/Running/Complete/Error` states with guarded transitions. C33 may use synchronous generation/export calls; C35/C36 supplies worker execution without changing the view-state contract.
- Catalog load validates and publishes immutable snapshots through `CatalogPublisher`; failures preserve the previous active catalog.
- Support load/save/save-as/new/delete, read-only protect/unlock, recipe load/save, render/generation changes, explicit Generate, export, and session restore/save through existing use cases.
- Read-only real-sky/protected catalogs reject generation edits. New procedural sky resets approved defaults and clears active catalog until generation succeeds.
- `GeneratorViewState` is a plain read-only snapshot with no framework types. Include active catalog/list entries, settings values, job state/progress, camera, notifications, error details, dirty/pending flags, and UI visibility.
- `GeneratorStateView` projects state without mutating it. `IFileDialog` abstracts open/save/folder selection for C34.
- No global mutable state, event bus, platform dialogs in tests, or hidden I/O on view drawing.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Presenter tests cover every action, state transition, failure preservation, read-only protection, recipe/session round-trip, pending generation, synchronous generation/export results, and view projection.
- Verify no Infrastructure/Windows/D3D11/ImGui/nlohmann include enters Application.
- Run version scenarios and Release package checks; clean temporary outputs/caches and preserve images.

### Rollback

- Revert C33 presenter/view-state/dialog/tests files. Preserve C30-C32 and prior use cases.
