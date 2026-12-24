# Implementation Plan: TheStars

## 1. Overview

### 1.1 Project Name

TheStars.

### 1.2 Description

TheStars is an embeddable real-time C++ and HLSL library for real-sky and deterministic procedural starfields. It supplies independently adaptable catalog, generation, coordinate, color, shader, and rendering contracts. TheStars Generator is a standalone reference consumer for preview, authoring, save/load, profiling, and cubemap-face export.

### 1.3 Target Platform & Runtime

- **OS**: Windows 10/11 x64 for D3D11 and the generator; platform-independent Core source.
- **Runtime**: C++20, D3D11 feature level 11.0, Shader Model 5.0, Python 3.11+ for tools.
- **Build**: MSVC, CMake 3.28+, Windows SDK 10.0.22621+.
- **Distribution**: CMake targets `TheStars::Core` and `TheStars::D3D11`, static libraries, Python CLIs, `TheStarsGenerator-<version>-win-x64.zip`.

### 1.4 Language & Dependencies

- **Primary language**: C++20.
- **Shader language**: HLSL Shader Model 5.0 compiled by `fxc`.
- **Tools language**: Python 3.11+ standard library.
- **Core framework/engine**: None.
- **External libraries**: Dear ImGui `v1.93.1` for the generator; nlohmann/json `v3.12.0` for Infrastructure JSON.
- **Platform APIs**: Win32, D3D11, WIC.
- **Forbidden/restricted technologies**: KSP, Unity, Creation Engine, Fallout 4, game-specific integrations, global mutable renderer state, deferred D3D11 contexts, steady-state render heap allocation, process-global OS mutations.

### 1.5 Scope

- **In scope**: portable Core; legacy catalog compatibility; HYG conversion; deterministic generation; D3D11 rendering; standalone generator; recipes/session/settings; six-face PNG export; profiling; documentation; minimal external consumer; tests; packaging.
- **Out of scope**: game integrations, gameplay overlays, names/constellations, additional backends, stable C ABI, packed cubemaps, non-PNG exports, bit-exact legacy procedural regeneration, localization infrastructure, gamepad input.
- **MVP**: every external-library and generator acceptance criterion in the approved design, through Milestone 12.
- **Deferred**: non-Windows packages, language bindings, additional formats, star selection/naming, high-contrast theme, screen-reader support, legacy procedural emulation.

---

## 2. State Model (Step 1 Output)

### Entity: `Catalog`
- **Identity**: immutable `CatalogId` assigned at publication.
- **Lifetime**: persistent snapshot.
- **Attributes**: `Metadata: CatalogMetadata`; `Stars: immutable vector<StarRecord>`; `RecipeVersion: optional integer`.
- **Relationships**: owns metadata and records; optionally references a generation recipe.

### Entity: `CatalogMetadata`
- **Identity**: parent `CatalogId`.
- **Lifetime**: persistent.
- **Attributes**: display name, origin, read-only flag, custom-name flag, hero count, Euler rotation, UTC creation value, source name, source version, data license, legacy generation seed, eight legacy generation parameters.
- **Relationships**: contained by `Catalog`.

### Entity: `StarRecord`
- **Identity**: origin-qualified `SourceRecordId`.
- **Lifetime**: persistent inside an immutable catalog.
- **Attributes**: optional distance in parsecs, spectral type, flags, unit direction, apparent visual magnitude, linear RGB, Kelvin temperature.
- **Relationships**: contained by `Catalog`.

### Entity: `GenerationRecipe`
- **Identity**: schema version, algorithm version, settings fingerprint.
- **Lifetime**: persistent.
- **Attributes**: `SchemaVersion: integer`; `AlgorithmVersion: integer`; `Settings: GenerationSettings`.
- **Relationships**: reproduces a procedural `Catalog`.

### Entity: `ExportRequest`
- **Identity**: monotonic `ExportJobId`.
- **Lifetime**: transient request with persistent output.
- **Attributes**: output folder, face size, image format, include-recipe flag, overwrite flag, `CatalogId`.
- **Relationships**: references immutable catalog and render-settings snapshots.

### Entity: `ApplicationSettings`
- **Identity**: settings schema version.
- **Lifetime**: persistent.
- **Attributes**: export defaults, UI scale, vsync, GPU timing preference, window preferences.
- **Relationships**: consumed by generator startup and settings use cases.

### Entity: `SessionState`
- **Identity**: session schema version.
- **Lifetime**: persistent.
- **Attributes**: viewport camera, active catalog path, render settings, generation recipe, schema/algorithm versions.
- **Relationships**: restores the active `Catalog` and generator workspace.

### Entity: `GenerationJob`
- **Identity**: monotonic `GenerationJobId`.
- **Lifetime**: transient.
- **Attributes**: generation state, recipe, cancellation token, result.
- **Relationships**: publishes an accepted `Catalog` through `CatalogPublisher`.

### Entity: `ExportJob`
- **Identity**: monotonic `ExportJobId`.
- **Lifetime**: transient.
- **Attributes**: export state, request, current face, error.
- **Relationships**: executes one `ExportRequest`.

### Entity: `RenderStatistics`
- **Identity**: frame sequence number.
- **Lifetime**: transient.
- **Attributes**: frame time, CPU generation time, GPU total, fixed per-pass timings, counts, resolution, validity flags.
- **Relationships**: queried by performance views and benchmark reports.

### Entity: `ValidationReport`
- **Identity**: input identity or path.
- **Lifetime**: transient.
- **Attributes**: errors, warnings, accepted count, rejected count.
- **Relationships**: returned by validators and converters.

### Value Object / Enum: `SourceRecordId`
- `Origin: CatalogOrigin`; `Value: uint64`. The pair is stable within a catalog; legacy import defines deterministic mappings for missing Hipparcos IDs.

### Value Object / Enum: `CatalogId`
- Two unsigned 64-bit values assigned by `CatalogIdentityFactory`. File paths are storage keys rather than intrinsic identity.

### Value Object / Enum: `GenerationSettings`
- Every approved generation field: algorithm version, seed, count, apparent magnitude range, hero count, main-sequence strength, red-giant frequency, saturation, magnitude bias, population bias, clustering, disc, band, and bulge controls.

### Value Object / Enum: `RenderSettings`
- Exposure, star-size mode, angular sigma, legacy pixel sigma, bloom threshold/intensity/mode, tonemapping, output transform, extinction preview, dimming preview.

### Value Object / Enum: `Camera`
- Right/up/forward unit vectors and vertical FOV in radians.

### Value Object / Enum: `ViewportCameraState`
- Yaw, pitch, and vertical FOV in degrees; converted to `Camera` without camera translation.

### Value Object / Enum: `RenderTargetDesc`
- Width, height, color-space declaration, opaque caller target identity. Native D3D11 handles remain in `TheStars::D3D11`.

### Value Object / Enum: `Error`
- Stable `ErrorCode`, message, optional path, field, source line, and platform code.

### Value Object / Enum: `Result<T>`
- A value or `Error`; expected I/O, validation, and graphics failures use this type rather than exceptions crossing the public API.

### Value Object / Enum: `SettingDescriptor`
- Stable setting ID, value type, default, minimum, maximum, unit, regeneration flag, UI string ID.

### Value Object / Enum: Shared math types
- `Vector3`, `Color3`, and `EulerDegrees` are finite floating-point value objects with explicit units.

### Value Object / Enum: Enumerations
- `CatalogOrigin`: HYG, legacy, procedural, synthetic test.
- `SpectralType`: O, B, A, F, G, K, M, L, unknown.
- `StarFlags`: hero bit with legacy mapping.
- `StarSizeMode`: angular, legacy pixels.
- `BloomMode`: classic, soft HDR.
- `ToneMapping`: off, ACES.
- `OutputTransform`: linear, sRGB.
- `ImageFormat`: PNG.
- `CubemapFace`: +X, −X, +Y, −Y, +Z, −Z.
- `CatalogState`: Empty, Loading, Ready, Error.
- `GenerationState`: Idle, Pending, Running.
- `ExportState`: Idle, Running, Complete, Error.
- `ErrorCode`: stable categories for input, validation, unsupported version, I/O, generation, render initialization, device removal, readback, encoding, and cancelled work.

---

## 3. Component Responsibilities (Step 2 Output)

### Component: `CatalogValidator`
- **Responsibility**: Validates canonical catalog invariants.
- **Layer**: Core.
- **Type**: Validator.
- **Collaborators**: `ValidationReport`.
- **State access**: reads `Catalog`, `CatalogMetadata`, `StarRecord`.

### Component: `GenerationSettingsValidator`
- **Responsibility**: Validates one generation settings value object.
- **Layer**: Core.
- **Type**: Validator.
- **Collaborators**: `SettingDescriptor`.
- **State access**: reads `GenerationSettings`.

### Component: `RenderSettingsValidator`
- **Responsibility**: Validates one render settings value object.
- **Layer**: Core.
- **Type**: Validator.
- **Collaborators**: `SettingDescriptor`.
- **State access**: reads `RenderSettings`.

### Component: `PcgStream`
- **Responsibility**: Produces deterministic unsigned random values.
- **Layer**: Core.
- **Type**: Random value generator.
- **Collaborators**: `SphereSampler`, `ProceduralCatalogGenerator`.
- **State access**: advances only its own private cursor.

### Component: `SphereSampler`
- **Responsibility**: Produces uniform celestial directions.
- **Layer**: Core.
- **Type**: Mathematical query.
- **Collaborators**: `PcgStream`.
- **State access**: writes generated `Vector3` values.

### Component: `GalacticDensityField`
- **Responsibility**: Computes directional stellar acceptance density.
- **Layer**: Core.
- **Type**: Mathematical query.
- **Collaborators**: `GenerationSettings`.
- **State access**: reads direction and generation values.

### Component: `StellarPopulationModel`
- **Responsibility**: Assigns stellar physical properties.
- **Layer**: Core.
- **Type**: Domain model.
- **Collaborators**: `BlackbodyColorMap`, `CatalogColorizer`.
- **State access**: writes new `StarRecord` values.

### Component: `BlackbodyColorMap`
- **Responsibility**: Converts temperature to linear RGB.
- **Layer**: Core.
- **Type**: Mathematical query.
- **Collaborators**: `Color3`.
- **State access**: none.

### Component: `CatalogColorizer`
- **Responsibility**: Applies configured star-color saturation.
- **Layer**: Core.
- **Type**: Domain transformation.
- **Collaborators**: `Color3`.
- **State access**: writes uncommitted generated records.

### Component: `CoordinateTransform`
- **Responsibility**: Applies documented catalog rotations.
- **Layer**: Core.
- **Type**: Mathematical query.
- **Collaborators**: `EulerDegrees`, `Vector3`.
- **State access**: none.

### Component: `ProceduralCatalogGenerator`
- **Responsibility**: Creates an immutable catalog from one recipe.
- **Layer**: Core.
- **Type**: Generator.
- **Collaborators**: all Core generation components, `CatalogValidator`.
- **State access**: creates `Catalog` from `GenerationRecipe`.

### Component: `CatalogIdentityFactory`
- **Responsibility**: Assigns an identity to a completed catalog.
- **Layer**: Application.
- **Type**: Factory.
- **Collaborators**: `Catalog`.
- **State access**: writes catalog identity during publication.

### Component: `CatalogLoader`
- **Responsibility**: Loads a validated catalog snapshot.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `ICatalogRepository`, `CatalogValidator`, `CatalogPublisher`.
- **State access**: replaces active catalog after success.

### Component: `CatalogSaver`
- **Responsibility**: Saves an immutable catalog snapshot.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `ICatalogRepository`.
- **State access**: reads `Catalog`; writes persistent bytes.

### Component: `CatalogBrowser`
- **Responsibility**: Queries catalog metadata from storage.
- **Layer**: Application.
- **Type**: Query service.
- **Collaborators**: `ICatalogRepository`.
- **State access**: reads `CatalogMetadata`.

### Component: `GenerationJobQueue`
- **Responsibility**: Schedules newest-request generation work.
- **Layer**: Application.
- **Type**: Job coordinator.
- **Collaborators**: `IGenerationExecutor`, `ProceduralCatalogGenerator`, `CatalogPublisher`.
- **State access**: writes `GenerationJob`; publishes accepted `Catalog`.

### Component: `CatalogPublisher`
- **Responsibility**: Publishes the active immutable catalog snapshot.
- **Layer**: Application.
- **Type**: State publication service.
- **Collaborators**: `CatalogIdentityFactory`.
- **State access**: atomically replaces active `Catalog`.

### Component: `SessionLoader`
- **Responsibility**: Restores a validated generator session.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `ISessionRepository`, validators, `CatalogLoader`.
- **State access**: writes `SessionState` after validation.

### Component: `SessionSaver`
- **Responsibility**: Persists generator session state.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `ISessionRepository`.
- **State access**: reads and saves `SessionState`.

### Component: `SettingsLoader`
- **Responsibility**: Loads validated application settings.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `ISettingsRepository`.
- **State access**: writes `ApplicationSettings` after validation.

### Component: `SettingsSaver`
- **Responsibility**: Persists application settings.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `ISettingsRepository`.
- **State access**: reads and saves `ApplicationSettings`.

### Component: `RecipeLoader`
- **Responsibility**: Loads a complete generation recipe.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `IRecipeRepository`, `GenerationSettingsValidator`.
- **State access**: writes pending `GenerationRecipe`.

### Component: `RecipeSaver`
- **Responsibility**: Persists a complete generation recipe.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `IRecipeRepository`.
- **State access**: reads and saves `GenerationRecipe`.

### Component: `ExportCoordinator`
- **Responsibility**: Executes one immutable cubemap export request.
- **Layer**: Application.
- **Type**: Use case.
- **Collaborators**: `ICubemapRenderer`, `IImageEncoder`, `IRecipeRepository`.
- **State access**: writes `ExportJob` and output files.

### Component: `BenchmarkRunner`
- **Responsibility**: Executes documented benchmark scenarios.
- **Layer**: Application.
- **Type**: Benchmark service.
- **Collaborators**: `IClock`, `IRenderStatisticsSource`.
- **State access**: reads statistics; writes benchmark reports.

### Component: `GeneratorPresenter`
- **Responsibility**: Coordinates generator user intentions.
- **Layer**: Application.
- **Type**: Presenter.
- **Collaborators**: Application use cases, `IFileDialog`.
- **State access**: updates generator session and job states.

### Component: `GeneratorStateView`
- **Responsibility**: Projects session state into read-only UI state.
- **Layer**: Application.
- **Type**: View-state projection.
- **Collaborators**: `GeneratorViewState`, `IRenderStatisticsSource`.
- **State access**: reads generator state.

### Component: `StrcCatalogRepository`
- **Responsibility**: Implements catalog persistence with checked `STRC` I/O.
- **Layer**: Infrastructure.
- **Type**: Repository.
- **Collaborators**: `StrcReader`, `StrcWriter`, `IFileSystem`.
- **State access**: reads/writes catalog files.

### Component: `JsonSettingsRepository`
- **Responsibility**: Implements versioned application-settings persistence.
- **Layer**: Infrastructure.
- **Type**: Repository.
- **Collaborators**: nlohmann/json, `IFileSystem`.
- **State access**: reads/writes settings JSON.

### Component: `JsonSessionRepository`
- **Responsibility**: Implements versioned session persistence.
- **Layer**: Infrastructure.
- **Type**: Repository.
- **Collaborators**: nlohmann/json, `IFileSystem`.
- **State access**: reads/writes session JSON.

### Component: `JsonRecipeRepository`
- **Responsibility**: Implements versioned recipe persistence.
- **Layer**: Infrastructure.
- **Type**: Repository.
- **Collaborators**: nlohmann/json, `IFileSystem`.
- **State access**: reads/writes recipe JSON.

### Component: `WindowsFileSystem`
- **Responsibility**: Provides checked file access with atomic replacement.
- **Layer**: Infrastructure.
- **Type**: File-system adapter.
- **Collaborators**: Win32 file APIs.
- **State access**: reads/writes files.

### Component: `WicImageEncoder`
- **Responsibility**: Encodes pixel spans as PNG files.
- **Layer**: Infrastructure.
- **Type**: Image encoder.
- **Collaborators**: WIC, `IFileSystem`.
- **State access**: writes image files.

### Component: `D3D11Renderer`
- **Responsibility**: Renders immutable catalogs into caller targets.
- **Layer**: Infrastructure.
- **Type**: Renderer.
- **Collaborators**: Core settings/catalog/camera, `D3D11ResourceFactory`, `D3D11RenderStateScope`, `D3D11GpuTimer`.
- **State access**: owns renderer resources; writes caller target pixels.

### Component: `D3D11ResourceFactory`
- **Responsibility**: Creates renderer resources with rollback.
- **Layer**: Infrastructure.
- **Type**: Factory.
- **Collaborators**: D3D11, embedded shader blobs.
- **State access**: owns partially created resources until construction completes.

### Component: `D3D11RenderStateScope`
- **Responsibility**: Restores caller rendering state at scope exit.
- **Layer**: Infrastructure.
- **Type**: Scoped state guard.
- **Collaborators**: D3D11 immediate context.
- **State access**: captures/restores touched D3D11 state.

### Component: `D3D11GpuTimer`
- **Responsibility**: Measures fixed rendering passes.
- **Layer**: Infrastructure.
- **Type**: Profiling query.
- **Collaborators**: D3D11 timestamp queries.
- **State access**: writes `RenderStatistics`.

### Component: `StandardGenerationExecutor`
- **Responsibility**: Runs generation work on a worker.
- **Layer**: Infrastructure.
- **Type**: Executor.
- **Collaborators**: C++ worker thread, cancellation tokens.
- **State access**: owns worker execution state.

### Component: `SystemClock`
- **Responsibility**: Supplies monotonic timestamps.
- **Layer**: Infrastructure.
- **Type**: Clock adapter.
- **Collaborators**: C++ chrono.
- **State access**: none.

### Component: `Win32Window`
- **Responsibility**: Owns the generator desktop window.
- **Layer**: Infrastructure.
- **Type**: Window adapter.
- **Collaborators**: Win32, D3D11 swap chain.
- **State access**: owns window/swap-chain lifetime.

### Component: `Win32InputRouter`
- **Responsibility**: Routes desktop input around UI capture.
- **Layer**: Infrastructure.
- **Type**: Input adapter.
- **Collaborators**: Win32, Dear ImGui, `ViewportCameraState`.
- **State access**: updates viewport camera from accepted input.

### Component: `Win32FileDialog`
- **Responsibility**: Presents native path-selection dialogs.
- **Layer**: Infrastructure.
- **Type**: Dialog adapter.
- **Collaborators**: Win32 common dialogs.
- **State access**: returns selected paths.

### Component: `ImGuiGeneratorView`
- **Responsibility**: Draws read-only generator view state.
- **Layer**: Infrastructure.
- **Type**: Passive view.
- **Collaborators**: Dear ImGui, `GeneratorViewState`, `UiStrings`.
- **State access**: sends user actions to `GeneratorPresenter`.

### Component: `ImGuiStyle`
- **Responsibility**: Applies approved visual tokens.
- **Layer**: Infrastructure.
- **Type**: Presentation policy.
- **Collaborators**: Dear ImGui style.
- **State access**: writes ImGui style during initialization/scaling.

### Component: `Composition`
- **Responsibility**: Wires concrete generator dependencies.
- **Layer**: Infrastructure composition root.
- **Type**: Dependency-injection root.
- **Collaborators**: all concrete generator infrastructure and application use cases.
- **State access**: owns application object lifetimes.

### Component: `HygCsvReader`
- **Responsibility**: Reads typed HYG source rows.
- **Layer**: Python Infrastructure.
- **Type**: CSV reader.
- **Collaborators**: Python csv, `ValidationReport`.
- **State access**: reads source CSV.

### Component: `HygStarTransform`
- **Responsibility**: Converts one source row into a star record.
- **Layer**: Python Core.
- **Type**: Transformation.
- **Collaborators**: color/temperature functions, catalog record values.
- **State access**: none.

### Component: `StrcCodec`
- **Responsibility**: Implements the documented binary catalog format.
- **Layer**: Python Infrastructure.
- **Type**: Binary codec.
- **Collaborators**: Python struct, canonical record values.
- **State access**: reads/writes checked bytes.

### Component: `ConversionCli`
- **Responsibility**: Exposes HYG catalog conversion.
- **Layer**: Python Application.
- **Type**: CLI entry point.
- **Collaborators**: `HygCsvReader`, `HygStarTransform`, `StrcCodec`.
- **State access**: writes selected output files and reports.

### Component: `ValidationCli`
- **Responsibility**: Exposes catalog validation.
- **Layer**: Python Application.
- **Type**: CLI entry point.
- **Collaborators**: `StrcCodec`.
- **State access**: writes validation reports.

---

## 4. Data Flow Diagram (Step 3 Output)

```text
[HYG CSV path] --(bytes)--> [HygCsvReader] --(typed rows)--> [HygStarTransform]
    --(records + diagnostics)--> [Validation/Sorting] --(canonical catalog)--> [StrcCodec]
    --(atomic STRC bytes + report)--> [Catalog file + CLI output]

[Catalog path] --(bytes)--> [StrcCatalogRepository] --(canonical values)--> [CatalogValidator]
    --(validated snapshot)--> [CatalogPublisher] --(immutable Catalog)--> [D3D11Renderer]
[Consumer camera/settings/target] --(Core values + native target)--> [D3D11Renderer]
    --(star primitives)--> [HDR target] --(selected bloom/output stages)--> [Caller render target]
[D3D11GpuTimer] --(valid timings)--> [RenderStatistics] --(read-only values)--> [Consumer/Performance view]

[Generator settings input] --(user intention)--> [GeneratorPresenter]
    --(GenerationRecipe)--> [GenerationJobQueue] --(job)--> [StandardGenerationExecutor]
    --(recipe)--> [ProceduralCatalogGenerator] --(new snapshot + request ID)--> [CatalogPublisher]
    --(accepted immutable Catalog)--> [Viewport]
    +--(explicit save action)--> [CatalogSaver/RecipeSaver] --(atomic files)--> [User paths]

[ExportRequest + immutable snapshots] --> [ExportCoordinator]
    --(six fixed Camera values)--> [ICubemapRenderer] --(pixel spans)--> [IImageEncoder]
    --(six atomic PNG writes)--> [Output folder]
    +--(face progress)--> [GeneratorPresenter] --(view state)--> [ImGuiGeneratorView]

[Startup] --> [SettingsLoader + SessionLoader] --(validated settings/session)--> [GeneratorPresenter]
    --(active catalog path)--> [CatalogLoader] --(active snapshot)--> [Viewport]
[Clean exit/explicit save] --> [SessionSaver + SettingsSaver] --(atomic JSON)--> [%APPDATA%/TheStars]
```

All splits use direct calls. Progress uses scoped callbacks. No global event bus or implicit render callback is introduced.

---

## 5. Interface Definitions (Step 4 Output)

### Interface: `ICatalogRepository`
- **Defined in layer**: Application/Catalog.
- **Implemented by**: `StrcCatalogRepository`.
- **Consumed by**: `CatalogLoader`, `CatalogSaver`, `CatalogBrowser`.
- **Methods**:
  - `Load(path) -> Result<Catalog>`: decode one complete catalog.
  - `Save(path, catalog, overwrite) -> Result<None>`: atomically encode one catalog.
  - `ReadMetadata(path) -> Result<CatalogMetadata>`: read checked header metadata.
  - `Enumerate(folder) -> Result<vector<CatalogMetadata>>`: list readable catalog metadata.

### Interface: `ISettingsRepository`
- **Defined in layer**: Application/Settings.
- **Implemented by**: `JsonSettingsRepository`.
- **Consumed by**: `SettingsLoader`, `SettingsSaver`.
- **Methods**:
  - `Load(path) -> Result<ApplicationSettings>`: decode settings.
  - `Save(path, settings) -> Result<None>`: atomically persist settings.

### Interface: `ISessionRepository`
- **Defined in layer**: Application/Session.
- **Implemented by**: `JsonSessionRepository`.
- **Consumed by**: `SessionLoader`, `SessionSaver`.
- **Methods**:
  - `Load(path) -> Result<SessionState>`: decode session.
  - `Save(path, session) -> Result<None>`: atomically persist session.

### Interface: `IRecipeRepository`
- **Defined in layer**: Application/Generation.
- **Implemented by**: `JsonRecipeRepository`.
- **Consumed by**: `RecipeLoader`, `RecipeSaver`, `ExportCoordinator`.
- **Methods**:
  - `Load(path) -> Result<GenerationRecipe>`: decode complete recipe.
  - `Save(path, recipe) -> Result<None>`: atomically persist complete recipe.

### Interface: `IFileSystem`
- **Defined in layer**: Application/Persistence.
- **Implemented by**: `WindowsFileSystem`.
- **Consumed by**: concrete repositories, `WicImageEncoder`.
- **Methods**:
  - `Read(path) -> Result<ByteSpanOwner>`: read checked complete bytes.
  - `WriteAtomic(path, bytes, overwrite) -> Result<None>`: commit checked bytes atomically.
  - `Enumerate(path, extension) -> Result<vector<Path>>`: enumerate matching files.
  - `Exists(path) -> Result<bool>`: query path existence.

### Interface: `IGenerationExecutor`
- **Defined in layer**: Application/Generation.
- **Implemented by**: `StandardGenerationExecutor`.
- **Consumed by**: `GenerationJobQueue`.
- **Methods**:
  - `Start(jobId, recipe, completion) -> Result<None>`: start worker generation.
  - `Cancel(jobId) -> None`: cooperatively cancel selected work.
  - `Shutdown() -> None`: stop and join worker execution.

### Interface: `ICubemapRenderer`
- **Defined in layer**: Application/Export.
- **Implemented by**: `D3D11Renderer`.
- **Consumed by**: `ExportCoordinator`.
- **Methods**:
  - `RenderFace(catalog, settings, face, size) -> Result<ImagePixels>`: render/read back one fixed-orientation face.

### Interface: `IImageEncoder`
- **Defined in layer**: Application/Export.
- **Implemented by**: `WicImageEncoder`.
- **Consumed by**: `ExportCoordinator`.
- **Methods**:
  - `EncodePng(path, pixels, width, height, overwrite) -> Result<None>`: atomically encode one PNG.

### Interface: `IClock`
- **Defined in layer**: Application/Timing.
- **Implemented by**: `SystemClock`.
- **Consumed by**: `BenchmarkRunner`, `GeneratorPresenter`.
- **Methods**:
  - `Now() -> MonotonicTimestamp`: query monotonic time.

### Interface: `ILogSink`
- **Defined in layer**: Application/Diagnostics.
- **Implemented by**: `GeneratorLogSink`, `ConsoleLogSink`.
- **Consumed by**: Application use cases.
- **Methods**:
  - `Write(severity, code, message) -> None`: record caller-controlled diagnostics outside renderer hot paths.

### Interface: `IFileDialog`
- **Defined in layer**: Application/Generator.
- **Implemented by**: `Win32FileDialog`.
- **Consumed by**: `GeneratorPresenter`.
- **Methods**:
  - `OpenFile(title, filters) -> Result<Path>`: choose an existing file.
  - `SaveFile(title, filters, suggestedName) -> Result<Path>`: choose an output file.
  - `ChooseFolder(title) -> Result<Path>`: choose an output directory.

### Interface: `IRenderStatisticsSource`
- **Defined in layer**: Application/Performance.
- **Implemented by**: `D3D11GpuTimer`.
- **Consumed by**: `BenchmarkRunner`, `GeneratorStateView`.
- **Methods**:
  - `Snapshot() -> RenderStatistics`: read the latest complete timing set.

`TheStars::D3D11` additionally exposes direct construction, catalog publication, target resize, render, statistics query, and destruction contracts against Core types. This concrete public API is the external real-time integration surface; it does not require Application interfaces.

---

## 6. Pattern Selection (Step 5 Output)

| Problem / Concern | Selected Pattern | Justification |
|---|---|---|
| Catalog/job/export modes | State Machine | Explicit modes have guarded transitions and permitted actions |
| Persistent domain records | Repository / Data Access | File storage needs domain-facing operations with in-memory substitutes |
| Ordered conversion/render/export work | Fixed Pipeline | Stages have ordered explicit inputs/outputs |
| ImGui action/display separation | Model–View–Presenter | Passive view requires a testable presenter without data binding |
| Fallible renderer initialization | Factory Method | Multi-stage resource creation needs rollback |
| Worker result publication | Immutable Snapshot | Ownership stays explicit across worker and render threads |
| Concrete dependency wiring | Composition Root | Generator startup selects concrete infrastructure in one place |
| Deterministic algorithms | None — direct functions | Fixed algorithms need no runtime extension mechanism |
| Single-caller progress | Scoped direct callback | One-to-one progress needs no event bus |
| Resource ownership | Composition over inheritance | Renderer/resources compose value and RAII members without deep hierarchies |
| Process/global state | Explicit ownership | Caller-owned objects replace global mutable renderer state |

---

## 7. Project Structure (Step 6 Output)

The complete planned file tree is:

```text
TheStars/
├── AGENTS.md
├── README.md
├── LICENSE
├── DATA_LICENSE.txt
├── THIRD_PARTY_NOTICES.md
├── CHANGELOG.md
├── CMakeLists.txt
├── CMakePresets.json
├── .gitignore
├── .gitattributes
├── cmake/
│   ├── dependencies.cmake
│   ├── shaders.cmake
│   ├── TheStarsConfig.cmake.in
│   └── packaging.cmake
├── include/TheStars/
│   ├── Core/
│   │   ├── Catalog.h
│   │   ├── CatalogMetadata.h
│   │   ├── CatalogValidator.h
│   │   ├── Camera.h
│   │   ├── Color.h
│   │   ├── Error.h
│   │   ├── GenerationSettings.h
│   │   ├── MathTypes.h
│   │   ├── ProceduralCatalogGenerator.h
│   │   ├── RenderSettings.h
│   │   ├── Result.h
│   │   ├── SettingDescriptor.h
│   │   ├── StarRecord.h
│   │   └── ValidationReport.h
│   └── D3D11/
│       ├── D3D11Renderer.h
│       ├── RenderStatistics.h
│       └── RenderTarget.h
├── src/
│   ├── main.cpp
│   ├── AppConfig.h
│   ├── Composition.cpp
│   ├── Composition.h
│   ├── Core/
│   │   ├── README.md
│   │   ├── Catalog/
│   │   │   ├── Catalog.cpp
│   │   │   ├── CatalogValidator.cpp
│   │   │   └── SettingDescriptor.cpp
│   │   ├── Generation/
│   │   │   ├── BlackbodyColorMap.cpp
│   │   │   ├── BlackbodyColorMap.h
│   │   │   ├── CatalogColorizer.cpp
│   │   │   ├── CatalogColorizer.h
│   │   │   ├── GalacticDensityField.cpp
│   │   │   ├── GalacticDensityField.h
│   │   │   ├── GenerationSettingsValidator.cpp
│   │   │   ├── PcgStream.cpp
│   │   │   ├── PcgStream.h
│   │   │   ├── ProceduralCatalogGenerator.cpp
│   │   │   ├── SphereSampler.cpp
│   │   │   ├── SphereSampler.h
│   │   │   ├── StellarPopulationModel.cpp
│   │   │   └── StellarPopulationModel.h
│   │   └── Rendering/
│   │       ├── CoordinateTransform.cpp
│   │       ├── CoordinateTransform.h
│   │       ├── RenderSettingsValidator.cpp
│   │       ├── StarProjection.cpp
│   │       └── StarProjection.h
│   ├── Application/
│   │   ├── README.md
│   │   ├── Catalog/
│   │   │   ├── CatalogBrowser.cpp
│   │   │   ├── CatalogBrowser.h
│   │   │   ├── CatalogIdentityFactory.cpp
│   │   │   ├── CatalogIdentityFactory.h
│   │   │   ├── CatalogLoader.cpp
│   │   │   ├── CatalogLoader.h
│   │   │   ├── CatalogPublisher.cpp
│   │   │   ├── CatalogPublisher.h
│   │   │   ├── CatalogSaver.cpp
│   │   │   ├── CatalogSaver.h
│   │   │   └── ICatalogRepository.h
│   │   ├── Diagnostics/ILogSink.h
│   │   ├── Export/
│   │   │   ├── ExportCoordinator.cpp
│   │   │   ├── ExportCoordinator.h
│   │   │   ├── ICubemapRenderer.h
│   │   │   └── IImageEncoder.h
│   │   ├── Generation/
│   │   │   ├── GenerationJobQueue.cpp
│   │   │   ├── GenerationJobQueue.h
│   │   │   ├── IGenerationExecutor.h
│   │   │   ├── IRecipeRepository.h
│   │   │   ├── RecipeLoader.cpp
│   │   │   ├── RecipeLoader.h
│   │   │   ├── RecipeSaver.cpp
│   │   │   └── RecipeSaver.h
│   │   ├── Generator/
│   │   │   ├── GeneratorPresenter.cpp
│   │   │   ├── GeneratorPresenter.h
│   │   │   ├── GeneratorStateView.cpp
│   │   │   ├── GeneratorStateView.h
│   │   │   ├── GeneratorViewState.h
│   │   │   └── IFileDialog.h
│   │   ├── Performance/
│   │   │   ├── BenchmarkRunner.cpp
│   │   │   ├── BenchmarkRunner.h
│   │   │   ├── IClock.h
│   │   │   └── IRenderStatisticsSource.h
│   │   ├── Persistence/IFileSystem.h
│   │   ├── Session/
│   │   │   ├── ISessionRepository.h
│   │   │   ├── SessionLoader.cpp
│   │   │   ├── SessionLoader.h
│   │   │   ├── SessionSaver.cpp
│   │   │   └── SessionSaver.h
│   │   └── Settings/
│   │       ├── ISettingsRepository.h
│   │       ├── SettingsLoader.cpp
│   │       ├── SettingsLoader.h
│   │       ├── SettingsSaver.cpp
│   │       └── SettingsSaver.h
│   └── Infrastructure/
│       ├── README.md
│       ├── Catalog/
│       │   ├── StrcCatalogRepository.cpp
│       │   ├── StrcCatalogRepository.h
│       │   ├── StrcConstants.h
│       │   ├── StrcReader.cpp
│       │   ├── StrcReader.h
│       │   ├── StrcWriter.cpp
│       │   └── StrcWriter.h
│       ├── Diagnostics/
│       │   ├── ConsoleLogSink.cpp
│       │   ├── ConsoleLogSink.h
│       │   ├── GeneratorLogSink.cpp
│       │   └── GeneratorLogSink.h
│       ├── Export/
│       │   ├── WicImageEncoder.cpp
│       │   └── WicImageEncoder.h
│       ├── Generation/
│       │   ├── StandardGenerationExecutor.cpp
│       │   └── StandardGenerationExecutor.h
│       ├── Generator/
│       │   ├── ImGuiGeneratorView.cpp
│       │   ├── ImGuiGeneratorView.h
│       │   ├── ImGuiStyle.cpp
│       │   ├── ImGuiStyle.h
│       │   ├── UiStrings.h
│       │   ├── Win32FileDialog.cpp
│       │   ├── Win32FileDialog.h
│       │   ├── Win32InputRouter.cpp
│       │   ├── Win32InputRouter.h
│       │   ├── Win32Window.cpp
│       │   └── Win32Window.h
│       ├── Persistence/
│       │   ├── JsonRecipeRepository.cpp
│       │   ├── JsonRecipeRepository.h
│       │   ├── JsonSessionRepository.cpp
│       │   ├── JsonSessionRepository.h
│       │   ├── JsonSettingsRepository.cpp
│       │   ├── JsonSettingsRepository.h
│       │   ├── WindowsFileSystem.cpp
│       │   └── WindowsFileSystem.h
│       ├── Rendering/D3D11/
│       │   ├── D3D11GpuTimer.cpp
│       │   ├── D3D11GpuTimer.h
│       │   ├── D3D11Renderer.cpp
│       │   ├── D3D11RenderStateScope.cpp
│       │   ├── D3D11RenderStateScope.h
│       │   ├── D3D11ResourceFactory.cpp
│       │   └── D3D11ResourceFactory.h
│       └── Timing/
│           ├── SystemClock.cpp
│           └── SystemClock.h
├── shaders/
│   ├── StarSplat.vert.hlsl
│   ├── StarSplat.pixel.hlsl
│   ├── Fullscreen.hlsl
│   ├── ClassicComposite.hlsl
│   ├── SoftPrefilter.hlsl
│   ├── BlurX.hlsl
│   ├── BlurY.hlsl
│   ├── Upscale.hlsl
│   ├── SoftComposite.hlsl
│   └── ShaderLayout.hlsli
├── tools/
│   ├── README.md
│   ├── convert_hyg.py
│   ├── validate_catalog.py
│   └── thestars/
│       ├── __init__.py
│       ├── catalog_format.py
│       ├── color.py
│       ├── hyg_csv.py
│       └── reports.py
├── assets/
│   ├── catalogs/RealSky.bin
│   ├── config/
│   │   ├── default_settings.json
│   │   ├── settings.schema.json
│   │   ├── session.schema.json
│   │   └── recipe.schema.json
│   ├── data/
│   └── templates/
├── examples/MinimalD3D11/
│   ├── CMakeLists.txt
│   ├── main.cpp
│   └── README.md
├── tests/
│   ├── CMakeLists.txt
│   ├── Core.Tests/
│   │   ├── CatalogTests.cpp
│   │   ├── GenerationTests.cpp
│   │   ├── MathTests.cpp
│   │   └── SettingsTests.cpp
│   ├── Application.Tests/
│   │   ├── CatalogUseCaseTests.cpp
│   │   ├── ExportTests.cpp
│   │   ├── GenerationJobTests.cpp
│   │   ├── PresenterTests.cpp
│   │   └── SessionTests.cpp
│   ├── Infrastructure.Tests/
│   │   ├── D3D11RendererTests.cpp
│   │   ├── D3D11StateTests.cpp
│   │   ├── JsonRepositoryTests.cpp
│   │   ├── StrcRepositoryTests.cpp
│   │   └── WicEncoderTests.cpp
│   ├── Python.Tests/
│   │   ├── test_catalog_format.py
│   │   ├── test_color.py
│   │   └── test_hyg_csv.py
│   └── data/
│       ├── synthetic_stars.csv
│       ├── minimal_v4.bin
│       ├── minimal_v5.bin
│       ├── minimal_v6.bin
│       └── default.recipe.json
├── docs/
│   ├── plans/
│   ├── images/
│   ├── api.md
│   ├── catalog-format.md
│   ├── coordinates.md
│   ├── export.md
│   ├── generation-recipes.md
│   ├── generator.md
│   ├── integration.md
│   ├── licensing.md
│   ├── performance.md
│   └── rendering-contract.md
└── .flybywire/
    ├── active/
    ├── finished/
    ├── archive/
    ├── knowledge/
    └── indices/
```

| File Path | Contains | Responsibility |
|---|---|---|
| `include/TheStars/Core/Catalog.h`; `src/Core/Catalog/Catalog.cpp` | `Catalog` | Immutable catalog snapshot |
| `include/TheStars/Core/CatalogMetadata.h` | `CatalogMetadata`, `CatalogOrigin` | Catalog provenance and presentation metadata |
| `include/TheStars/Core/StarRecord.h` | `StarRecord`, `SourceRecordId`, spectral/flag enums | Canonical star values |
| `include/TheStars/Core/CatalogValidator.h`; `src/Core/Catalog/CatalogValidator.cpp` | `CatalogValidator` | Canonical invariant validation |
| `include/TheStars/Core/GenerationSettings.h` | `GenerationSettings`, `GenerationRecipe` | Complete generation values |
| `include/TheStars/Core/RenderSettings.h` | `RenderSettings`, render enums | Complete render values |
| `include/TheStars/Core/Camera.h` | `Camera`, `ViewportCameraState` | Camera values and units |
| `include/TheStars/Core/MathTypes.h`; `include/TheStars/Core/Color.h` | Vector/color/Euler values | Explicit mathematical units |
| `include/TheStars/Core/Error.h`; `include/TheStars/Core/Result.h` | `Error`, `Result<T>` | Stable expected-failure results |
| `include/TheStars/Core/ValidationReport.h` | `ValidationReport` | Validation diagnostics |
| `include/TheStars/Core/SettingDescriptor.h`; `src/Core/Catalog/SettingDescriptor.cpp` | Setting descriptors | Central defaults/ranges metadata |
| `src/Core/Generation/PcgStream.h/.cpp` | `PcgStream` | Deterministic random values |
| `src/Core/Generation/SphereSampler.h/.cpp` | `SphereSampler` | Uniform sphere directions |
| `src/Core/Generation/GalacticDensityField.h/.cpp` | `GalacticDensityField` | Directional density |
| `src/Core/Generation/StellarPopulationModel.h/.cpp` | `StellarPopulationModel` | Stellar physical properties |
| `src/Core/Generation/BlackbodyColorMap.h/.cpp` | `BlackbodyColorMap` | Temperature-to-RGB conversion |
| `src/Core/Generation/CatalogColorizer.h/.cpp` | `CatalogColorizer` | Generated color saturation |
| `src/Core/Generation/GenerationSettingsValidator.cpp` | `GenerationSettingsValidator` | Generation validation |
| `include/TheStars/Core/ProceduralCatalogGenerator.h`; `src/Core/Generation/ProceduralCatalogGenerator.cpp` | `ProceduralCatalogGenerator` | Deterministic catalog generation |
| `src/Core/Rendering/CoordinateTransform.h/.cpp` | `CoordinateTransform` | Catalog rotations |
| `src/Core/Rendering/RenderSettingsValidator.cpp` | `RenderSettingsValidator` | Render validation |
| `src/Core/Rendering/StarProjection.h/.cpp` | `StarProjection` | Camera projection math |
| `include/TheStars/D3D11/D3D11Renderer.h` | Public renderer | External D3D11 integration API |
| `include/TheStars/D3D11/RenderStatistics.h` | `RenderStatistics` | Profiling values |
| `include/TheStars/D3D11/RenderTarget.h` | Native render-target values | Caller target contract |
| `src/Application/Catalog/ICatalogRepository.h` | `ICatalogRepository` | Catalog persistence boundary |
| `src/Application/Catalog/CatalogIdentityFactory.h/.cpp` | `CatalogIdentityFactory` | Catalog identity assignment |
| `src/Application/Catalog/CatalogLoader.h/.cpp` | `CatalogLoader` | Validated catalog loading |
| `src/Application/Catalog/CatalogSaver.h/.cpp` | `CatalogSaver` | Catalog saving |
| `src/Application/Catalog/CatalogBrowser.h/.cpp` | `CatalogBrowser` | Catalog metadata queries |
| `src/Application/Catalog/CatalogPublisher.h/.cpp` | `CatalogPublisher` | Immutable snapshot publication |
| `src/Application/Generation/IGenerationExecutor.h` | `IGenerationExecutor` | Worker execution boundary |
| `src/Application/Generation/IRecipeRepository.h` | `IRecipeRepository` | Recipe persistence boundary |
| `src/Application/Generation/GenerationJobQueue.h/.cpp` | `GenerationJobQueue` | Newest-request scheduling |
| `src/Application/Generation/RecipeLoader.h/.cpp` | `RecipeLoader` | Recipe loading |
| `src/Application/Generation/RecipeSaver.h/.cpp` | `RecipeSaver` | Recipe saving |
| `src/Application/Export/ICubemapRenderer.h` | `ICubemapRenderer` | Face-render boundary |
| `src/Application/Export/IImageEncoder.h` | `IImageEncoder` | Image encoding boundary |
| `src/Application/Export/ExportCoordinator.h/.cpp` | `ExportCoordinator` | Immutable six-face export |
| `src/Application/Session/ISessionRepository.h` | `ISessionRepository` | Session persistence boundary |
| `src/Application/Session/SessionLoader.h/.cpp` | `SessionLoader` | Session restoration |
| `src/Application/Session/SessionSaver.h/.cpp` | `SessionSaver` | Session persistence |
| `src/Application/Settings/ISettingsRepository.h` | `ISettingsRepository` | Settings persistence boundary |
| `src/Application/Settings/SettingsLoader.h/.cpp` | `SettingsLoader` | Settings loading |
| `src/Application/Settings/SettingsSaver.h/.cpp` | `SettingsSaver` | Settings persistence |
| `src/Application/Generator/IFileDialog.h` | `IFileDialog` | Native dialog boundary |
| `src/Application/Generator/GeneratorViewState.h` | `GeneratorViewState` | Passive-view values |
| `src/Application/Generator/GeneratorPresenter.h/.cpp` | `GeneratorPresenter` | User-intention coordination |
| `src/Application/Generator/GeneratorStateView.h/.cpp` | `GeneratorStateView` | Read-only view projection |
| `src/Application/Performance/IClock.h` | `IClock` | Monotonic clock boundary |
| `src/Application/Performance/IRenderStatisticsSource.h` | `IRenderStatisticsSource` | Profiling query boundary |
| `src/Application/Performance/BenchmarkRunner.h/.cpp` | `BenchmarkRunner` | Benchmark execution |
| `src/Application/Persistence/IFileSystem.h` | `IFileSystem` | Checked file I/O boundary |
| `src/Application/Diagnostics/ILogSink.h` | `ILogSink` | Caller-controlled diagnostics |
| `src/Infrastructure/Catalog/StrcConstants.h` | Binary constants | Checked format constants |
| `src/Infrastructure/Catalog/StrcReader.h/.cpp` | `StrcReader` | Legacy catalog decoding |
| `src/Infrastructure/Catalog/StrcWriter.h/.cpp` | `StrcWriter` | v6 catalog encoding |
| `src/Infrastructure/Catalog/StrcCatalogRepository.h/.cpp` | `StrcCatalogRepository` | Catalog repository implementation |
| `src/Infrastructure/Persistence/JsonSettingsRepository.h/.cpp` | `JsonSettingsRepository` | Settings JSON implementation |
| `src/Infrastructure/Persistence/JsonSessionRepository.h/.cpp` | `JsonSessionRepository` | Session JSON implementation |
| `src/Infrastructure/Persistence/JsonRecipeRepository.h/.cpp` | `JsonRecipeRepository` | Recipe JSON implementation |
| `src/Infrastructure/Persistence/WindowsFileSystem.h/.cpp` | `WindowsFileSystem` | Checked atomic file I/O |
| `src/Infrastructure/Export/WicImageEncoder.h/.cpp` | `WicImageEncoder` | PNG encoding |
| `src/Infrastructure/Generation/StandardGenerationExecutor.h/.cpp` | `StandardGenerationExecutor` | Worker execution |
| `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp` | `D3D11Renderer` implementation | Real-time rendering |
| `src/Infrastructure/Rendering/D3D11/D3D11ResourceFactory.h/.cpp` | `D3D11ResourceFactory` | Rollback-safe resource construction |
| `src/Infrastructure/Rendering/D3D11/D3D11RenderStateScope.h/.cpp` | `D3D11RenderStateScope` | Caller-state restoration |
| `src/Infrastructure/Rendering/D3D11/D3D11GpuTimer.h/.cpp` | `D3D11GpuTimer` | Per-pass GPU timing |
| `src/Infrastructure/Generator/Win32Window.h/.cpp` | `Win32Window` | Desktop window lifetime |
| `src/Infrastructure/Generator/Win32InputRouter.h/.cpp` | `Win32InputRouter` | Capture-aware input |
| `src/Infrastructure/Generator/Win32FileDialog.h/.cpp` | `Win32FileDialog` | Native path selection |
| `src/Infrastructure/Generator/ImGuiGeneratorView.h/.cpp` | `ImGuiGeneratorView` | Passive generator UI |
| `src/Infrastructure/Generator/ImGuiStyle.h/.cpp` | `ImGuiStyle` | Visual design tokens |
| `src/Infrastructure/Generator/UiStrings.h` | String IDs and English strings | Central user-facing strings |
| `src/Infrastructure/Diagnostics/GeneratorLogSink.h/.cpp` | `GeneratorLogSink` | Generator diagnostics |
| `src/Infrastructure/Diagnostics/ConsoleLogSink.h/.cpp` | `ConsoleLogSink` | CLI diagnostics |
| `src/Infrastructure/Timing/SystemClock.h/.cpp` | `SystemClock` | Monotonic time |
| `src/main.cpp` | Entry point | CLI version path and application startup |
| `src/AppConfig.h` | Application constants | Version and path constants |
| `src/Composition.h/.cpp` | `Composition` | Concrete dependency wiring |
| `shaders/*.hlsl`; `shaders/ShaderLayout.hlsli` | HLSL pipeline | Adaptable rendering implementation |
| `tools/thestars/catalog_format.py` | `StrcCodec` | Python binary format |
| `tools/thestars/color.py` | Color/temperature functions | Python color transforms |
| `tools/thestars/hyg_csv.py` | `HygCsvReader`, `HygStarTransform` | HYG row input/transform |
| `tools/thestars/reports.py` | Report formatting | Conversion/validation messages |
| `tools/convert_hyg.py`; `tools/validate_catalog.py` | `ConversionCli`, `ValidationCli` | Separate conversion/validation entry points |
| `assets/config/*.json` | Defaults/schemas | Versioned persistence contracts |
| `assets/catalogs/RealSky.bin` | Real-sky catalog | Bundled HYG v42 data |
| `examples/MinimalD3D11/main.cpp` | External consumer | Minimal integration proof |
| `tests/Core.Tests/*.cpp` | Core tests | Domain verification |
| `tests/Application.Tests/*.cpp` | Application tests | Use-case verification |
| `tests/Infrastructure.Tests/*.cpp` | Infrastructure tests | File/render/export verification |
| `tests/Python.Tests/*.py` | Python tests | Converter/codec verification |
| `tests/data/*` | Golden fixtures | Cross-language contracts |
| `docs/*.md` | User/integration documentation | Consumer guidance |
| `cmake/*.cmake`; root build files | Build/package configuration | Reproducible deliverables |

### Step 6 Target Mapping

- `TheStarsCore`: public Core headers plus `src/Core`; standard library only.
- `TheStarsD3D11`: public D3D11 headers plus `src/Infrastructure/Rendering/D3D11`; links `TheStarsCore` and system D3D11 libraries only.
- `TheStarsApplication`: `src/Application`; links `TheStarsCore`.
- Generator infrastructure targets: catalog/persistence/export/generation/UI code; link only their required layers/dependencies.
- `TheStarsGenerator`: entry point and composition root.
- `TheStarsMinimalD3D11`: example; links `TheStarsCore` and `TheStarsD3D11` only.
- Python tools share golden fixtures through documented formats rather than C++ linkage.

---

## 8. Dependencies & Error Handling (Step 7 Output)

### External Dependencies

| Library / API | Version | Purpose | Risk Level |
|---|---|---|---|
| C++ standard library | C++20 | Core/public API | Low |
| MSVC | Initial verified C++20 toolchain | Native build | Medium |
| CMake | 3.28+ | Build/package configuration | Low |
| Windows SDK | 10.0.22621+ | Win32/D3D11/WIC/fxc | Medium |
| D3D11 | Feature level 11.0 | Renderer | High |
| HLSL/fxc | Shader Model 5.0 | Shader build | Medium |
| Dear ImGui | `v1.93.1` | Generator UI | Medium |
| nlohmann/json | `v3.12.0` | Infrastructure JSON | Medium |
| WIC | Windows 10/11 | PNG export | Medium |
| Python | 3.11+ | Catalog tools | Low |
| HYG | v42 | Real-sky source data | High licensing/data provenance |
| RenderDoc | Optional | Graphics debugging | Low |

Dear ImGui and nlohmann/json use immutable commits/tags in `cmake/dependencies.cmake`, with hashes and license notices. Dependency downloads are configurable for offline/vendored builds. Core and `TheStars::D3D11` do not fetch or expose either library.

### Error Handling Strategy

| Failure Scenario | Detection | Response | User Notification |
|---|---|---|---|
| CSV row malformed | Typed field parse failure | Strict fail-fast or default skip; zero valid rows fails | CLI line error and summary |
| CSV has no valid stars | Accepted count zero | Abort without output | `error.csvEmpty` |
| Catalog unsupported | Magic/version check | Reject before allocation/publication | `error.unsupportedCatalog` |
| Catalog malformed/truncated | Checked length/count/value decode | Reject complete document | `error.malformedCatalog` |
| JSON invalid/incompatible | Parse/schema/version validation | Preserve active state/files | Path/field result error |
| Invalid generation settings | Descriptor/range/cross-field validation | Block Generate | `error.invalidSettings` |
| Stale generation result | Request ID mismatch | Discard result | No error; latest job continues |
| Cancelled generation | Cooperative token | Return to valid pending/idle state | `status.generationCancelled` |
| Output exists | Existence check before write | Require overwrite approval | Confirmation/CLI `--overwrite` guidance |
| File write fails | Checked temporary write/replace | Preserve old file; clean temporary | Path/platform error |
| Renderer resource creation fails | HRESULT at named stage | Reverse-order RAII rollback | Factory result error |
| D3D11 device removed | Device/removal HRESULT | Stop renderer; require recreation | `error.deviceRemoved` |
| GPU query disjoint/unavailable | Query status/validity | Mark timings invalid; continue pixels | Performance validity display |
| Face readback fails | Map/staging result | Abort remaining export | Face-specific error |
| PNG encoding fails | WIC result/atomic write | Preserve prior output | Face/path error |
| Startup UI/swap-chain fails | Win32/D3D11 creation result | Exit cleanly | Startup dialog |
| Dependency unavailable | CMake package/source check | Stop configuration | Dependency/version/offline guidance |

### Logging

- **Core target**: none; optional caller diagnostics contain no implicit global sink.
- **Library target**: optional scoped callback supplied by consumer.
- **Generator target**: caller-owned sink with optional `%APPDATA%/TheStars/logs` output.
- **CLI target**: stdout for reports, stderr for errors, nonzero failure exit.
- **Levels**: error, warning, info, debug; debug disabled by default in release.
- **Format**: stable event code plus plain-text message; optional structured JSONL generator output.
- **Hot path**: renderer emits no per-frame log allocation or string formatting.

---

## 9. Milestones (Step 8 Output)

| # | Milestone | Components Implemented | Verification Method | Success Criteria | Chunk Group |
|---|---|---|---|---|---|
| 1 | Build pipeline smoke | CMake targets, entry point, composition root, CTest, Python package smoke | Configure, build, run | `TheStarsGenerator --version` prints version; native/Python smoke tests pass | G1 |
| 2 | Canonical Core model | Records, metadata, settings, math, descriptors, validators | Native unit tests | Valid models pass; invalid values produce stable field errors | G2 |
| 3 | Legacy catalog compatibility | `STRC` reader/writer/repository, golden v4-v6 data | Golden/negative/round-trip tests | v4-v6 load; v6 saves; malformed input preserves active state | G3 |
| 4 | Real-sky conversion package | Python HYG pipeline, validator, full catalog, attribution | Synthetic and full-catalog tests | Full 109,400-star output matches approved metadata/counts/notices | G4 |
| 5 | Deterministic procedural generation | PCG, sampler, density, population, color, generator, recipes | Golden and repeated-process tests | Same complete recipe/version produces identical canonical records | G5 |
| 6 | Minimal real-time renderer | D3D11 factory/resources, additive star primitives, minimal consumer | Known-vector/readback/state tests | External sample renders expected stars and correct overlap | G6 |
| 7 | Complete render options | Both size modes, bloom paths, output options, state guards | Parameterized render tests | AC12-AC15 and AC23-AC24 pass | G7 |
| 8 | Cubemap and PNG export | Face orientations, readback, WIC, export use case | Seam/format/failure tests | Six valid PNGs and optional recipe commit correctly | G8 |
| 9 | Interactive generator | Win32 shell, ImGui MVP, catalog/session/settings UI | Interactive/UI/filesystem tests | Real-sky navigation, authoring controls, persistence match design | G9 |
| 10 | Responsive authoring | Worker executor, job states, snapshot publication | Concurrency and interactive tests | UI stays responsive; stale results never publish | G10 |
| 11 | Profiling and hardening | GPU timings, benchmarks, allocation/leak/device tests | Reference hardware and fault injection | Required timings/reports and native safety gates pass | G11 |
| 12 | Documentation and release package | All guides, API comments, example docs, packaging | Clean-consumer/package/license/string audits | All 28 acceptance criteria pass | G12 |

Dependencies are strictly acyclic: each milestone depends only on all preceding verified milestones. The MVP is achievable with Milestones 1–12 and requires no deferred feature.

---

## 10. Open Questions / Assumptions

No open questions remain.

- **Assumption**: the repository remains private until the user selects a public release.
- **Assumption**: original code uses MIT; HYG-derived data retains CC BY-SA 4.0.
- **Assumption**: dependency archives/commits are pinned and hash-verified during bootstrap.
- **Assumption**: Dear ImGui `v1.93.1` and nlohmann/json `v3.12.0` are the initial reviewed pins.
- **Assumption**: Segoe UI is provided by supported Windows installations.
- **Assumption**: reference hardware/driver details are captured during benchmark execution.
- **Assumption**: legacy catalog import is the compatibility path for existing procedural skies.
- **Assumption**: the v3 FlyByWire reference tree remains available for PlanImplementation.

---

## Plan Checklist (Agent Self-Verification)

- [x] Every entity in Section 2 has a clear identity and lifetime classification.
- [x] Every component in Section 3 has a single-responsibility description without “and” / “or.”
- [x] Every cross-boundary dependency in Section 5 has an interface in Core or Application.
- [x] Dependency direction (Core ← Application ← Infrastructure) is never violated in Section 7.
- [x] Every pattern in Section 6 has a stated justification matching its “Use When” condition.
- [x] Every milestone in Section 9 has an observable, testable success criterion.
- [x] No God Classes, no global mutable state, no deep inheritance trees.
- [x] The MVP in Section 1.5 is achievable with Milestones 1 through 12 only.
