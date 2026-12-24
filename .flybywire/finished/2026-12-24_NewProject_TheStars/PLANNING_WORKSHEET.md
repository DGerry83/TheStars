# Planning Worksheet: TheStars

## Date: 2026-12-24

## Design Spec Reference

[Approved DESIGN_SPEC.md](../../finished/2026-12-24_DesignSpec_TheStars/DESIGN_SPEC.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| `SourceRecordId` | Origin enum + unsigned 64-bit value | `Origin: CatalogOrigin`; `Value: uint64` | Identifies a `StarRecord` within its source | Persistent |
| `StarRecord` | `SourceRecordId` | `DistancePc: optional float`; `SpectralType: enum`; `Flags: bitset`; `Direction: Vector3`; `ApparentMagnitude: float`; `Color: Color3`; `TemperatureK: float` | Contained by immutable `Catalog` | Persistent |
| `CatalogMetadata` | Parent `CatalogId` | `DisplayName: UTF-8 string`; `Origin: CatalogOrigin`; `ReadOnly: bool`; `HeroCount: uint32`; `Rotation: EulerDegrees`; `CreatedUtc: string`; `SourceName: string`; `SourceVersion: string`; `DataLicense: string`; `GenerationSeed: int`; `GenerationParams: array<float,8>`; `HasCustomName: bool` | Describes one catalog | Persistent |
| `Catalog` | Immutable `CatalogId` assigned at publication | `Metadata: CatalogMetadata`; `Stars: immutable vector<StarRecord>`; `RecipeVersion: optional integer` | Owns records; references optional recipe identity | Persistent snapshot |
| `GenerationSettings` | Value object | Seed, count, magnitude range, hero count, population, color, disc, band, bulge fields from approved Section 9 | Contained by `GenerationRecipe` | Persistent |
| `GenerationRecipe` | Schema version + algorithm version + settings fingerprint | `SchemaVersion: integer`; `AlgorithmVersion: integer`; `Settings: GenerationSettings` | Reproduces a procedural catalog | Persistent |
| `RenderSettings` | Value object | Exposure, size mode, sigma values, bloom values/mode, tonemapping, output transform, extinction, dimming | Supplied to renderer | Persistent in session |
| `Camera` | Value object | `Right/Up/Forward: Vector3`; `VerticalFovRadians: float` | Supplies orientation to renderer | Transient in library; persistent in generator session |
| `ViewportCameraState` | Value object | `YawDegrees/PitchDegrees/VerticalFovDegrees: float` | Converts to `Camera` | Persistent in session |
| `RenderTargetDesc` | Value object | `Width/Height: uint32`; `ColorSpace: enum`; `TargetIdentity: opaque caller token` | Describes caller output | Transient |
| `ExportRequest` | Monotonic `ExportJobId` | `OutputFolder: path`; `FaceSize: enum`; `Format: ImageFormat`; `IncludeRecipe: bool`; `Overwrite: bool`; `CatalogId` | References immutable catalog/settings snapshots | Transient request; output persistent |
| `ApplicationSettings` | Schema version | Export defaults, UI scale, vsync, GPU timing, window preferences | Loaded by settings use cases | Persistent |
| `SessionState` | Schema version | Camera, active catalog path, render settings, generation recipe, recipe version | Restores generator workspace | Persistent |
| `GenerationJob` | Monotonic `GenerationJobId` | `State: GenerationState`; `Recipe`; `CancellationToken`; `Result` | Publishes accepted `Catalog` | Transient |
| `ExportJob` | Monotonic `ExportJobId` | `State: ExportState`; `Request`; `CurrentFace`; `Error` | Produces six images | Transient |
| `RenderStatistics` | Frame sequence number | Frame time, CPU generation time, GPU total, fixed per-pass timings, counts, resolution | Read by performance view | Transient |
| `Error` | Stable `ErrorCode` enum | `Code`; `Message`; `Path`; `Field`; `Line`; `PlatformCode` | Carried by `Result<T>` | Transient |
| `SettingDescriptor` | Stable string setting ID | Value type, default, minimum, maximum, unit, regeneration flag, UI string ID | Drives validation/UI metadata | Static immutable |
| `ValidationReport` | Input identity/path | `Errors: vector<Error>`; `Warnings: vector<Error>`; accepted/rejected counts | Returned by validators/converters | Transient |

Value enums include `CatalogOrigin`, `SpectralType`, `StarFlags`, `StarSizeMode`, `BloomMode`, `ToneMapping`, `OutputTransform`, `ImageFormat`, `CubemapFace`, `CatalogState`, `GenerationState`, `ExportState`, and `ErrorCode`.

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both | Layer |
|---|---|---|---|
| `CatalogValidator` | Validates canonical catalog invariants | Query | Core |
| `GenerationSettingsValidator` | Validates one generation settings value object | Query | Core |
| `RenderSettingsValidator` | Validates one render settings value object | Query | Core |
| `PcgStream` | Produces deterministic unsigned random values | Query with private cursor | Core |
| `SphereSampler` | Produces uniform celestial directions | Query | Core |
| `GalacticDensityField` | Computes directional stellar acceptance density | Query | Core |
| `StellarPopulationModel` | Assigns stellar physical properties | Query | Core |
| `BlackbodyColorMap` | Converts temperature to linear RGB | Query | Core |
| `CatalogColorizer` | Applies configured star-color saturation | Command on generated record | Core |
| `CoordinateTransform` | Applies documented catalog rotations | Query | Core |
| `ProceduralCatalogGenerator` | Creates an immutable catalog from one recipe | Command | Core |
| `CatalogIdentityFactory` | Assigns an identity to a completed catalog | Command | Application |
| `CatalogLoader` | Loads a validated catalog snapshot | Command | Application |
| `CatalogSaver` | Saves an immutable catalog snapshot | Command | Application |
| `CatalogBrowser` | Queries catalog metadata from storage | Query | Application |
| `GenerationJobQueue` | Schedules newest-request generation work | Command | Application |
| `CatalogPublisher` | Publishes the active immutable catalog snapshot | Command | Application |
| `SessionLoader` | Restores a validated generator session | Command | Application |
| `SessionSaver` | Persists generator session state | Command | Application |
| `SettingsLoader` | Loads validated application settings | Command | Application |
| `SettingsSaver` | Persists application settings | Command | Application |
| `RecipeLoader` | Loads a complete generation recipe | Command | Application |
| `RecipeSaver` | Persists a complete generation recipe | Command | Application |
| `ExportCoordinator` | Executes one immutable cubemap export request | Command | Application |
| `BenchmarkRunner` | Executes documented benchmark scenarios | Both | Application |
| `GeneratorPresenter` | Coordinates generator user intentions | Both | Application |
| `GeneratorStateView` | Projects session state into read-only UI state | Query | Application |
| `StrcCatalogRepository` | Implements catalog persistence with checked `STRC` I/O | Both | Infrastructure |
| `JsonSettingsRepository` | Implements versioned application-settings persistence | Both | Infrastructure |
| `JsonSessionRepository` | Implements versioned session persistence | Both | Infrastructure |
| `JsonRecipeRepository` | Implements versioned recipe persistence | Both | Infrastructure |
| `WindowsFileSystem` | Provides checked file access with atomic replacement | Both | Infrastructure |
| `WicImageEncoder` | Encodes pixel spans as PNG files | Command | Infrastructure |
| `D3D11Renderer` | Renders immutable catalogs into caller targets | Command | Infrastructure |
| `D3D11ResourceFactory` | Creates renderer resources with rollback | Command | Infrastructure |
| `D3D11RenderStateScope` | Restores caller rendering state at scope exit | Command | Infrastructure |
| `D3D11GpuTimer` | Measures fixed rendering passes | Query | Infrastructure |
| `StandardGenerationExecutor` | Runs generation work on a worker | Command | Infrastructure |
| `SystemClock` | Supplies monotonic timestamps | Query | Infrastructure |
| `Win32Window` | Owns the generator desktop window | Command | Infrastructure |
| `Win32InputRouter` | Routes desktop input around UI capture | Command | Infrastructure |
| `Win32FileDialog` | Presents native path-selection dialogs | Query | Infrastructure |
| `ImGuiGeneratorView` | Draws read-only generator view state | Query | Infrastructure |
| `ImGuiStyle` | Applies approved visual tokens | Command | Infrastructure |
| `Composition` | Wires concrete generator dependencies | Command | Infrastructure composition root |
| `HygCsvReader` | Reads typed HYG source rows | Query | Python Infrastructure |
| `HygStarTransform` | Converts one source row into a star record | Query | Python Core |
| `StrcCodec` | Implements the documented binary catalog format | Both | Python Infrastructure |
| `ConversionCli` | Exposes HYG catalog conversion | Command | Python Application |
| `ValidationCli` | Exposes catalog validation | Query | Python Application |

### Step 3 — Data Flow

**HYG conversion**

```text
CSV path
  --(bytes)--> HygCsvReader
  --(typed source rows)--> HygStarTransform
  --(star records + row diagnostics)--> validation/sorting
  --(canonical catalog)--> StrcCodec
  --(atomic binary file + conversion report)--> user-selected output
```

**Direct library rendering**

```text
Consumer files -> CatalogLoader -> validated immutable Catalog snapshot
Consumer UI/engine state -> validated Camera + RenderSettings + RenderTargetDesc
Catalog + Camera + RenderSettings + caller D3D11 target
  -> D3D11Renderer
  -> star splat -> selected bloom path -> selected output transform
  -> caller render target
D3D11GpuTimer -> RenderStatistics -> consumer callback/query
```

**Procedural authoring**

```text
Generator input -> GeneratorPresenter -> validated GenerationRecipe
GenerationRecipe -> GenerationJobQueue -> StandardGenerationExecutor
  -> ProceduralCatalogGenerator -> immutable Catalog
  -> CatalogPublisher (request ID check on render owner thread)
  -> viewport + optional CatalogSaver/RecipeSaver
```

**Cubemap export**

```text
ExportRequest + immutable Catalog + RenderSettings
  -> ExportCoordinator
  -> six fixed Camera orientations -> ICubemapRenderer
  -> readback pixel spans -> WicImageEncoder
  -> six atomic PNG files + optional RecipeSaver
  -> per-face progress -> GeneratorPresenter -> ImGuiGeneratorView
```

**Session persistence**

```text
Startup -> SettingsLoader + SessionLoader -> validated Settings/SessionState
  -> CatalogLoader -> active Catalog -> viewport
Clean exit/explicit save -> SessionSaver + SettingsSaver -> atomic JSON files
```

Splits such as catalog publication feeding both viewport and save operations use direct calls from `GeneratorPresenter`; no event bus is warranted. Progress uses scoped direct callbacks. Rendering stages are fixed calls selected by settings rather than dynamically registered handlers.

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `ICatalogRepository` | Application/Catalog | `StrcCatalogRepository` | `CatalogLoader`, `CatalogSaver`, `CatalogBrowser` | Catalog persistence contract |
| `ISettingsRepository` | Application/Settings | `JsonSettingsRepository` | `SettingsLoader`, `SettingsSaver` | Application-settings contract |
| `ISessionRepository` | Application/Session | `JsonSessionRepository` | `SessionLoader`, `SessionSaver` | Session persistence contract |
| `IRecipeRepository` | Application/Generation | `JsonRecipeRepository` | `RecipeLoader`, `RecipeSaver`, `ExportCoordinator` | Recipe persistence contract |
| `IFileSystem` | Application/Persistence | `WindowsFileSystem` | Concrete repositories, `WicImageEncoder` | Checked byte I/O with atomic writes |
| `IGenerationExecutor` | Application/Generation | `StandardGenerationExecutor` | `GenerationJobQueue` | Worker execution contract |
| `ICubemapRenderer` | Application/Export | `D3D11Renderer` | `ExportCoordinator` | Face rendering contract |
| `IImageEncoder` | Application/Export | `WicImageEncoder` | `ExportCoordinator` | PNG encoding contract |
| `IClock` | Application/Timing | `SystemClock` | `BenchmarkRunner`, presenter | Monotonic timing contract |
| `ILogSink` | Application/Diagnostics | `GeneratorLogSink`, `ConsoleLogSink` | Application use cases | Caller-controlled diagnostics |
| `IFileDialog` | Application/Generator | `Win32FileDialog` | `GeneratorPresenter` | Native path selection |
| `IRenderStatisticsSource` | Application/Performance | `D3D11GpuTimer` | `BenchmarkRunner`, `GeneratorStateView` | Profiling query contract |

`TheStars::D3D11` exposes a concrete C++ `D3D11Renderer` API directly against Core types. Application interfaces exist for generator/export testability; external real-time consumers are not required to use them. Public result objects contain stable error codes. Native handles appear only in the D3D11 public infrastructure header.

### Step 5 — Pattern Selection

| Problem / Concern | Selected Pattern | Justification |
|---|---|---|
| Distinct catalog/job/export modes | State Machine | Explicit modes have guarded transitions and permitted actions |
| Persistent domain records | Repository / Data Access | Load/save/query operations require file implementations with in-memory substitutes |
| Ordered conversion/render/export work | Fixed Pipeline | Stages have ordered explicit inputs/outputs |
| ImGui action/display separation | Model–View–Presenter | Passive view needs a testable presenter without data-binding support |
| Fallible renderer initialization | Factory Method | Multi-stage D3D11 construction needs rollback and result errors |
| Worker result publication | Immutable Snapshot | Ownership stays clear across worker and render threads |
| Concrete dependency wiring | Composition Root | Generator startup selects concrete infrastructure in one location |
| Deterministic algorithms | Direct simple code | Fixed functions need no runtime strategy registration |
| Single-caller progress | Scoped direct callback | One-to-one progress needs no event bus |
| Renderer/catalog ownership | Composition over inheritance | Concrete types own value/resource members without deep hierarchies |

### Step 6 — Project Layout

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
├── include/
│   └── TheStars/
│       ├── Core/
│       │   ├── Catalog.h
│       │   ├── CatalogMetadata.h
│       │   ├── CatalogValidator.h
│       │   ├── Camera.h
│       │   ├── Color.h
│       │   ├── Error.h
│       │   ├── GenerationSettings.h
│       │   ├── MathTypes.h
│       │   ├── ProceduralCatalogGenerator.h
│       │   ├── RenderSettings.h
│       │   ├── Result.h
│       │   ├── SettingDescriptor.h
│       │   ├── StarRecord.h
│       │   └── ValidationReport.h
│       └── D3D11/
│           ├── D3D11Renderer.h
│           ├── RenderStatistics.h
│           └── RenderTarget.h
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
│   │       └── StarProjection.cpp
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
│   │   ├── Diagnostics/
│   │   │   └── ILogSink.h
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
│   │   ├── Persistence/
│   │   │   └── IFileSystem.h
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
│       ├── Rendering/
│       │   └── D3D11/
│       │       ├── D3D11GpuTimer.cpp
│       │       ├── D3D11GpuTimer.h
│       │       ├── D3D11Renderer.cpp
│       │       ├── D3D11RenderStateScope.cpp
│       │       ├── D3D11RenderStateScope.h
│       │       ├── D3D11ResourceFactory.cpp
│       │       └── D3D11ResourceFactory.h
│       └── Timing/
│       │   ├── SystemClock.cpp
│       │   └── SystemClock.h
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
│   ├── catalogs/
│   │   └── RealSky.bin
│   ├── config/
│   │   ├── default_settings.json
│   │   ├── settings.schema.json
│   │   ├── session.schema.json
│   │   └── recipe.schema.json
│   ├── data/
│   └── templates/
├── examples/
│   └── MinimalD3D11/
│       ├── CMakeLists.txt
│       ├── main.cpp
│       └── README.md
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

Dependency direction is enforceable by target: Core links no project target; Application links Core; persistence/export/generator infrastructure links Application + Core; D3D11 infrastructure links Core only. The minimal example links Core + D3D11 only.

### Step 7 — Dependencies and Risks

| Dependency | Version | Purpose | Risk Level |
|---|---|---|---|
| C++ standard library | C++20 | Portable core/public API | Low |
| MSVC | Initial verified C++20 toolchain | Native build | Medium |
| CMake | 3.28+ | Build/package configuration | Low |
| Windows SDK | 10.0.22621+ | Win32/D3D11/WIC/fxc | Medium |
| D3D11 | Feature level 11.0 | Real-time renderer | High |
| HLSL/fxc | Shader Model 5.0 | Shader compilation | Medium |
| Dear ImGui | `v1.93.1` | Generator UI | Medium |
| nlohmann/json | `v3.12.0` | Infrastructure JSON | Medium |
| WIC | Windows 10/11 | PNG export | Medium |
| Python | 3.11+ | Catalog CLIs | Low |
| HYG v42 | v42 | Real-sky source data | High licensing/data provenance |
| RenderDoc | Optional installed version | External graphics debugging | Low |

| Integration Point | Failure Strategy | Consumer Notification |
|---|---|---|
| CSV read/parse | Strict fail-fast or default row skip; zero valid rows fails | `Result`/CLI line diagnostic and summary |
| `STRC`/JSON decode | Reject document before publication | Stable `ErrorCode`, path, field/line detail |
| Atomic file write | Preserve previous file; clean temporary file | Result error with path/platform code |
| Generation worker | Cooperatively cancel stale work; reject invalid recipe | Job state plus presenter error |
| D3D11 creation | Roll back partial resources immediately | Factory result with failing stage/HRESULT |
| D3D11 render | Restore state; stop on device removal | Result error and statistics state |
| GPU timestamps | Report unavailable/disjoint timing without affecting pixels | Timing validity flag |
| WIC/readback | Abort remaining faces; preserve previous outputs | Export error with face/path |
| ImGui/Win32 | Fail startup with actionable dialog | Startup error result/dialog |
| Dependency fetch | Pin immutable version; fail configure clearly | CMake configure diagnostic |

**Logging plan**: Core emits no implicit logs. Library consumers may provide a scoped diagnostics callback. Generator diagnostics use a caller-owned sink; file output lives under `%APPDATA%/TheStars/logs` and never performs per-frame heap allocation in the renderer. CLI information goes to stdout; errors go to stderr with nonzero exit status.

**Native constraints**: No global OS mutations. All renderer hot paths are allocation-free after resource/state changes. COM/resource handles use RAII. Factory rollback covers every partial-construction return. State scopes restore all touched D3D11 state. No deferred context support is implied.

### Step 8 — Verification Checkpoints (Sequential Milestones)

Milestones are sequential gates. A milestone starts only after its predecessor passes its frozen verification criteria. Each maps to a `PlanImplementation.md` chunk group.

| # | Milestone | Components | Verification | Success Criteria | PlanImplementation Chunk Group |
|---|---|---|---|---|---|
| 1 | Build pipeline smoke | CMake targets, entry point, composition root, CTest | Configure/build/run native smoke and Python smoke | `TheStarsGenerator --version` prints the version; all smoke tests pass | G1 |
| 2 | Canonical Core model | Catalog records, settings, math, validators | Native unit tests | Valid records pass; invalid values return stable errors | G2 |
| 3 | Legacy catalog compatibility | `STRC` codec/repository, golden v4-v6 fixtures | Golden decode/encode and negative tests | Legacy fixtures load; v6 round-trips; malformed inputs preserve state | G3 |
| 4 | Real-sky conversion package | Python HYG pipeline, validator, full `RealSky.bin`, attribution | Synthetic golden test; full catalog validation | Full 109,400-star catalog matches approved counts, rotation, license notices | G4 |
| 5 | Deterministic procedural generation | PCG, sampling, population, color, recipes | Golden recipe tests and repeated-process tests | Same recipe/version yields identical records; complete recipe round-trips | G5 |
| 6 | Minimal real-time renderer | D3D11 factory, star splat, external sample | Known-vector render and caller-state tests | External sample renders expected stars with correct additive overlap | G6 |
| 7 | Complete render options | Angular/legacy PSF, bloom paths, output options, state scopes | Parameterized image/readback tests | AC12-AC15 and AC23-AC24 pass | G7 |
| 8 | Cubemap and PNG export | Face cameras, readback, WIC encoder, export coordinator | Six-face seam/format/failure tests | Six valid PNGs and optional recipe export atomically | G8 |
| 9 | Interactive generator | Win32, ImGui, MVP, catalog/session UI | Real-sky launch and UI acceptance audit | Navigation/settings/load/save/session behavior matches Sections 6-9 | G9 |
| 10 | Responsive authoring | Generation worker, snapshot publication, job states | Concurrency and interactive generation tests | UI remains responsive; stale results never replace active catalog | G10 |
| 11 | Profiling and hardening | GPU timer, benchmark runner, failure injection | Reference benchmarks, leak/allocation/device tests | Required timings appear; reports and all native safety gates pass | G11 |
| 12 | Documentation and release package | Guides, API comments, example docs, package rules | Clean-consumer and clean-package smoke tests | AC1 and AC25-AC28 pass; all 28 acceptance criteria are green | G12 |
