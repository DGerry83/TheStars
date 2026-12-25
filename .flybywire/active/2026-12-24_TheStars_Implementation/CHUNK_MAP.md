# Chunk Map: TheStars Implementation

## Date: 2026-12-24

## Digest Reference

[PLAN_DIGEST.md](PLAN_DIGEST.md)

### Chunk List

Each chunk owns a narrow module or cohesive file set. `Contract output / verification` defines what downstream work can consume and the minimum focused evidence required.

| ID | Name | Type | Files/Records | Contract Output / Verification | Est. Complexity | Milestone | Status |
|---|---|---|---|---|---|---|---|
| C01 | Verified bootstrap pipeline | Foundation | Root CMake/presets; entry point; composition; smoke tests | Existing version output and installable targets; Debug/Release builds and 2/2 tests already passed | Low | M1 | Done |
| C02 | Core result and math values | Foundation | `Result.h`, `Error.h`, `MathTypes.h`, `Color.h`, `ValidationReport.h`; `MathTests.cpp` | Stable result/error/vector/color values; focused native tests pass | Med | M2 | Done |
| C03 | Canonical catalog records | Foundation | `Catalog.h`, `CatalogMetadata.h`, `StarRecord.h`, `Catalog.cpp` | Immutable catalog/record/source-ID values; compile and construction tests pass | Med | M2 | Done |
| C04 | Catalog invariant validation | Consumer | `CatalogValidator.h/.cpp`; `CatalogTests.cpp` | Checked catalog validation with stable field errors; valid/invalid fixture tests pass | Med | M2 | Done |
| C05 | Settings and camera contracts | Foundation | `GenerationSettings.h`, `RenderSettings.h`, `Camera.h`, `SettingDescriptor.h/.cpp` | Complete Section 9 values/defaults/descriptors; compile/default tests pass | Med | M2 | Done |
| C06 | Settings validation | Consumer | `GenerationSettingsValidator.cpp`, `RenderSettingsValidator.cpp`, `SettingsTests.cpp` | Range/cross-field/camera validation; boundary tests pass | Med | M2 | Done |
| C07 | Shared `STRC` golden codec | Foundation | `tools/thestars/catalog_format.py`; `test_catalog_format.py`; v4/v5/v6 golden fixtures | Explicit little-endian fixtures and Python codec; golden tests pass | Med | M3 | Done |
| C08 | Native `STRC` codec | Consumer | `StrcConstants.h`, `StrcReader.h/.cpp`, `StrcWriter.h/.cpp`; `StrcCodecTests.cpp` | C++ v4-v6 decode and v6 encode against shared fixtures; negative/round-trip tests pass | High | M3 | Done |
| C09 | Catalog/file repositories | Foundation | `IFileSystem.h`, `ICatalogRepository.h`; `WindowsFileSystem.h/.cpp`; `StrcCatalogRepository.h/.cpp` | Checked file I/O and catalog repository with atomic writes; repository tests pass | High | M3 | Done |
| C10 | Catalog application use cases | Consumer | Catalog identity/loader/saver/browser/publisher headers and sources; `CatalogUseCaseTests.cpp` | Validated load/save/query/publication behavior; failure-preservation tests pass | High | M3 | Done |
| C11 | HYG row transformation | Vertical slice | `color.py`, `hyg_csv.py`, `synthetic_stars.csv`; `test_color.py`, `test_hyg_csv.py` | Typed row conversion with Y flip, filtering, temperature/color, IDs/flags; synthetic golden tests pass | Med | M4 | Done |
| C12 | HYG conversion CLI | Consumer | `convert_hyg.py`, `reports.py`; conversion CLI tests | Explicit input/output/limit/strict/overwrite behavior and reports; CLI tests pass | Med | M4 | Done |
| C13 | Real-sky asset and validator | Integration | `validate_catalog.py`, `build_real_sky.py`, `assets/catalogs/RealSky.bin`, `tools/README.md` | Converter-built 109,400-star asset with approved rotation/notices; validation CLI and full-catalog checks pass | Med | M4 | Done |
| C13E | Expanded HYG + Tycho-2 package | Integration | Gzip expanded CSV, 250k/400k binaries, builder, notices/tests | Nested source record multisets match; full validation and packaging pass; C22/M11 render coverage scheduled | High | M4 | Done |
| C14 | Deterministic random sampling | Foundation | `PcgStream.h/.cpp`, `IntegerHash.h/.cpp`, `SphereSampler.h/.cpp`; `RandomTests.cpp` | Fixed PCG/integer hashes and uniform sphere vectors; golden/random-distribution tests pass | High | M5 | Done |
| C15 | Galactic density field | Foundation | `GalacticDensityField.h/.cpp`; `GalacticDensityTests.cpp` | Documented disc/band/bulge/noise density; boundary and golden tests pass | High | M5 | Done |
| C16 | Stellar population and color | Consumer | `StellarPopulationModel.h/.cpp`, `BlackbodyColorMap.h/.cpp`, `CatalogColorizer.h/.cpp`; `StellarPopulationTests.cpp` | Magnitude/temperature/spectral/distance/color behavior; golden tests pass | High | M5 | Done |
| C17 | Procedural catalog generator | Vertical slice | `ProceduralCatalogGenerator.h/.cpp`; `GenerationTests.cpp` | Complete deterministic catalog generation; repeated-process golden tests pass | High | M5 | Done |
| C18 | Recipe JSON persistence | Consumer | `IRecipeRepository.h`, `JsonRecipeRepository.h/.cpp`, recipe loader/saver, recipe schema/default fixture; JSON dependency pin; `TheStarsGenerate` CLI | Complete versioned recipe round-trip and migration errors; repository/CLI tests pass | High | M5 | Done |
| C19 | D3D11 public contract and resources | Foundation | Public D3D11 renderer/target/statistics headers; `D3D11ResourceFactory.h/.cpp`; initial `D3D11Renderer.cpp`; D3D11 target conversion | Caller-owned API and rollback-safe resource factory; target/package builds pass | High | M6 | Done |
| C20 | Shader build and star splat HLSL | Foundation | `cmake/shaders.cmake`, `ShaderLayout.hlsli`, `StarSplat.vert.hlsl`, `StarSplat.pixel.hlsl` | Named SM 5.0 blobs with Gaussian angular/legacy contracts; `fxc` compilation passes | High | M6 | Done |
| C21 | Additive D3D11 star renderer | Vertical slice | `D3D11Renderer.cpp`, `D3D11RenderStateScope.h/.cpp`, coordinate/projection helpers | Real-time catalog projection/splat into caller target with state restoration; focused runtime checks pass | High | M6 | Done |
| C22 | Minimal external renderer consumer | Integration | `D3D11RendererTests.cpp`; `examples/MinimalD3D11/` | Known-star/overlap/state proof through external consumer; sample and tests pass; loads and renders both expanded `hyg_v42_tycho2_250k.bin` and `hyg_v42_tycho2_400k.bin` alongside `RealSky.bin` | High | M6 | Done |
| C23 | Classic composite and output options | Consumer | `Fullscreen.hlsl`, `ClassicComposite.hlsl`; renderer updates; render tests | Exposure/bloom classic, Off/ACES, Linear/sRGB, extinction/dimming; parameterized readback tests pass | High | M7 | Done |
| C24 | Soft HDR bloom pipeline | Consumer | Soft prefilter/blur/upscale/composite HLSL; renderer updates; render tests | Complete Soft HDR pass chain and thresholds; golden/resource checks pass | High | M7 | Done |
| C25 | Renderer safety and PSF verification | Integration | `D3D11StateTests.cpp`, renderer/test updates | Angular/legacy PSF, early-exit state restoration, device removal, rollback, allocation checks pass | High | M7 | Done |
| C26 | Cubemap face rendering | Vertical slice | Public CubemapFace/ImagePixels; renderer face/readback implementation; `D3D11CubemapTests.cpp` | Six fixed 90° face images with correct orientation and continuous edges; readback tests pass | High | M8 | Done |
| C27 | WIC PNG encoder | Foundation | `Core/Image.h`, `IImageEncoder.h`, `WicImageEncoder.h/.cpp`; `WicEncoderTests.cpp` | Atomic checked PNG output from float pixels; decoded format/dimension/failure tests pass | Med | M8 | Done |
| C28 | Cubemap export use case | Consumer | `ICubemapRenderer.h`, `D3D11CubemapRenderer` adapter, `ExportCoordinator.h/.cpp`; `ExportTests.cpp` | Immutable six-face export with overwrite/progress/recipe behavior; integration tests pass | High | M8 | Done |
| C29 | ImGui pin and Win32 shell | Foundation | Dependency acquisition; `Win32Window.h/.cpp`; entry-point/composition updates | Pinned ImGui v1.93.1, DPI-aware window/swap chain, startup failure handling; shell smoke passes | High | M9 | Done |
| C30 | Capture-aware viewport input | Consumer | `Win32InputRouter.h/.cpp`; input tests | RMB look, wheel FOV, shortcuts, ImGui capture gating; interactive checks pass | Med | M9 | Done |
| C31 | Generator strings and visual style | Foundation | `UiStrings.h/.cpp`, `ImGuiStyle.h/.cpp`; `UiContractTests.cpp` | All Section 7 UI IDs and Section 6 tokens; string/style audit passes | Med | M9 | Done |
| C32 | Settings/session persistence | Vertical slice | Settings/session interfaces, JSON repositories, loader/saver use cases, schemas/defaults; `SessionTests.cpp`, repository tests | Atomic versioned settings/session restoration; defaults/version/failure tests pass | High | M9 | Done |
| C33 | Generator presenter and state projection | Vertical slice | Presenter/view-state headers/sources; `IFileDialog.h`; `PresenterTests.cpp` | Catalog/render/generation/export intentions and read-only view state; presenter tests pass | High | M9 | Pending |
| C34 | Dear ImGui starfield view | Consumer | `ImGuiGeneratorView.h/.cpp`; `Win32FileDialog.h/.cpp`; composition wiring | Catalog/render/main/advanced controls with no enable toggle; interactive save/load/new/delete/session acceptance passes | High | M9 | Pending |
| C35 | Worker generation pipeline | Vertical slice | `IGenerationExecutor.h`, `StandardGenerationExecutor.h/.cpp`, `GenerationJobQueue.h/.cpp`; `GenerationJobTests.cpp` | Cooperative cancellation, request IDs, owner-thread publication; concurrency tests pass | High | M10 | Pending |
| C36 | Responsive generator authoring | Integration | Presenter/view/composition updates | Pending/generating states, latest-request-wins behavior, responsive interactive generation; M10 acceptance passes | High | M10 | Pending |
| C37 | GPU timing and performance view | Vertical slice | `D3D11GpuTimer.h/.cpp`, statistics interfaces/view updates; timing tests | Valid total/per-pass timings with disjoint handling; performance tab displays values | High | M11 | Pending |
| C38 | Benchmark runner and reporting | Consumer | `IClock.h`, `SystemClock.h/.cpp`, `BenchmarkRunner.h/.cpp`; benchmark output/docs | Documented 1080p/4K and catalog-size reports with reference hardware, including `assets/catalogs/hyg_v42_tycho2_400k.bin` (400k stars); reproducible benchmark run passes | Med | M11 | Pending |
| C39 | Native safety fault-injection audit | Integration | Renderer/resource/timer tests and minimal fixes within those modules | Partial construction, teardown, state restoration, device removal, zero steady-state allocation, leak checks pass | High | M11 | Pending |
| C40 | Consumer and user documentation | Integration | `docs/`, README/example guide, API comments, licensing/string cross-references | Complete approved guides and minimal example instructions; documentation/link/string audits pass | Med | M12 | Pending |
| C41 | Release package and final acceptance | Integration | Packaging/build files, notices/changelog, release verification outputs | Clean package passes all 28 acceptance criteria and contains required files/notices | High | M12 | Pending |

### Dependency Graph

Arrows mean hard completion dependencies. Milestone boundaries are also hard dependencies: every chunk in M(N) requires the verified completion of M(N-1).

```text
C01
 └─► C02 ──► C03 ──► C04 ─┐
      └─► C05 ──► C06 ─────┤
                          ▼
                         C07 ──► C08 ──► C09 ──► C10
                                                   │
                                                   ▼
                                                  C11 ──► C12 ──► C13
                                                                   │
                         ┌─────────────────────────────────────────┤
                         ▼                                         ▼
                        C14                                       C15
                         │                                         │
                         ▼                                         │
                        C16                                         │
                         └──────────────────┬──────────────────────┘
                                            ▼
                                           C17 ──► C18
                                                    │
                                                    ▼
                                                   C19 ──► C20 ──► C21 ──► C22
                                                                             │
                                                                             ▼
                                                                            C23 ──► C24 ──► C25
                                                                                    ┌─────────┤
                                                                                    ▼         ▼
                                                                                   C26       C27
                                                                                    └────►C28◄┘
                                                                                        │
                                                                                        ▼
                                                                                       C29
                                                                              ┌──────────┼──────────┐
                                                                              ▼          ▼          ▼
                                                                             C30        C31        C32
                                                                                        │          │
                                                                                        ▼          │
                                                                                       C34 ◄───────┘
                                                                              M9 requires C30 + C34
                                                                                        │
                                                                                        ▼
                                                                                       C35 ──► C36
                                                                                                │
                                                                                                ▼
                                                                                               C37
                                                                                        ┌───────┤
                                                                                        ▼       ▼
                                                                                       C38     C39
                                                                                        └───────┤
                                                                                                ▼
                                                                                               C40 ──► C41
```

C26 and C28 are connected by `ICubemapRenderer`; C27 and C28 by `IImageEncoder`. C32 must complete before C34 because the view consumes validated settings/session behavior. C30 and C34 are independent after their own prerequisites and may run in parallel if no shared files are edited.

### Interface Contracts Between Chunks

| From | To | Contract | Rationale |
|---|---|---|---|
| C02 | C03-C06, C08-C41 | `Result<T>`, stable `Error`, finite math/color values | Shared expected-failure and numeric semantics |
| C03 | C04, C07-C10, C17-C28 | Immutable `Catalog`, `StarRecord`, `CatalogMetadata`, source-ID mapping | Canonical cross-language star model |
| C05 | C06, C17-C18, C21-C25, C32-C36 | Complete settings/camera values and descriptors | One source for defaults/ranges/units |
| C07 | C08, C11-C13 | Documented offsets, little-endian fields, golden v4-v6 fixtures | Python/native binary compatibility |
| C09 | C10, C18, C28, C32 | Atomic `IFileSystem` and repository result behavior | Consistent checked persistence |
| C10 | C22, C33-C36 | Active immutable catalog publication | Same snapshot semantics across consumers |
| C12 | C13 | Reusable converter API and conversion report | Reproducible RealSky generation without hand-editing binary data |
| C14 | C15-C17 | Fixed PCG stream and integer hash functions | Determinism independent of transcendental hash variance |
| C15/C16 | C17 | Pure density and population functions | Focused golden tests before full generation |
| C17/C18 | C33-C36 | `ProceduralCatalogGenerator` plus complete recipe repository | Reproducible authoring and restoration |
| C19 | C20-C28, C37-C39 | Caller-owned `D3D11Renderer` public API and resource factory | Stable external integration and failure handling |
| C20 | C21, C23-C24 | Embedded blob names, entry points, register map, PSF constants | C++/HLSL layout compatibility |
| C21 | C22-C26 | Additive star rendering and scoped state restoration | Base renderer for all later options |
| C26 | C28 | `ICubemapRenderer.RenderFace` returning checked pixels | Export independent of D3D11 types |
| C27 | C28 | `IImageEncoder.EncodePng` with atomic result | Replaceable image encoding |
| C29 | C30-C34 | Win32 window/swap-chain and initialized ImGui context | Generator shell lifetime |
| C31 | C34, C37, C40 | Stable UI string IDs and visual tokens | Exact approved UX inventory |
| C32 | C33-C34 | Validated settings/session repositories and use cases | Safe previous-session restoration |
| C33 | C34-C36 | `GeneratorViewState` and presenter actions | Passive ImGui view with testable behavior |
| C35 | C36 | Request IDs, cancellation token, completion callback | Stale results cannot publish |
| C37 | C38-C40 | `RenderStatistics` snapshot with validity flags | Benchmarks/UI consume the same measurements |

### Milestone Mapping

| Milestone | Chunks Advancing It | Verification Gate |
|---|---|---|
| M1 | C01 | Existing frozen bootstrap G1-G10 all PASS |
| M2 | C02-C06 | Canonical model/defaults compile; valid data passes; invalid values return stable errors |
| M3 | C07-C10 | v4-v6 golden import; v6 round-trip; malformed inputs and atomic failure behavior pass |
| M4 | C11-C13, C13E | Synthetic conversion passes; full RealSky has 109,400 stars, approved rotation, validation, and notices; expanded 250k/400k record multisets and Tycho-2 notices pass |
| M5 | C14-C18 | Golden generation is repeatable across clean processes; complete recipe JSON round-trips |
| M6 | C19-C22 | External sample renders expected stars with additive overlap and restored caller state, including loading and rendering both expanded 250k and 400k catalogs |
| M7 | C23-C25 | Both size/bloom/output modes pass; device/rollback/state/allocation checks pass |
| M8 | C26-C28 | Six valid oriented PNGs and optional recipe export; seam/failure tests pass |
| M9 | C29-C34 | Interactive real-sky navigation, settings, catalog actions, and session restoration match design |
| M10 | C35-C36 | UI remains responsive; newest request wins; stale results never publish |
| M11 | C37-C39 | Timings and reference reports exist (including measured 400k expanded catalog benchmarks at 1080p and 4K); native safety and fault-injection checks pass |
| M12 | C40-C41 | All 28 acceptance criteria pass; clean source/binary packages contain required docs/notices |

### Cross-Cutting Concerns

- Do not modify the completed bootstrap session's frozen `GATES.md`. Implementation-specific gates are created and frozen separately before Phase 3.
- Every chunk uses the current `AGENTS.md`, `ENVIRONMENT.md`, approved design, and Conventional Commits procedure.
- Every chunk runs focused tests plus the existing Debug CTest suite. Shared build/API changes also run Release and the external package consumer check.
- Core never gains platform/third-party dependencies. `TheStars::D3D11` never gains ImGui, JSON, WIC, or Application dependencies.
- Shared files such as `D3D11Renderer.cpp`, generator presenter/view, root CMake, and composition are assigned to sequential chunks.
- Public schemas and algorithm versions change only with documented migration and golden-fixture updates.
- Binary catalogs are generated by checked converter/fixture tooling; none are hand-edited.
- Each native rendering chunk records process-global state, hot-path allocation, and resource-acquisition verdicts in its chunk contract.
- Temporary stubs are avoided through sequential foundation-first execution. Existing interface targets are documented bootstrap scaffolding and become concrete targets in their owning chunks.
- Independent chunks may use secondary-profile sub-agents in parallel only when file sets are disjoint. High-risk groups require user approval before dispatch.

### Chunking Decisions & Rationale

- C01 is already verified by ProjectBootstrap and requires no duplicate execution.
- C03/C04 and C05/C06 separate data contracts from validation so downstream code consumes stable values before rules expand.
- C07 establishes shared binary fixtures before native and Python consumers evolve independently.
- C09/C10 separate concrete persistence from catalog use cases to prevent repository leakage into domain logic.
- C11-C13 separate row transformation, CLI behavior, and full-asset packaging so synthetic verification precedes the large HYG asset.
- C14-C16 are independent mathematical foundations; C17 integrates them only after golden tests pass.
- C19-C22 separate public API/resources, HLSL, renderer implementation, and external proof because D3D11 integration is high risk.
- C23/C24 and C26/C27 isolate independent shader/export concerns; shared renderer edits remain sequential.
- C29-C34 separate shell, input, visual tokens, persistence, presenter, and passive view to avoid a generator god class.
- C35/C36 isolate worker mechanics from UI wiring so request publication is tested before interactive integration.
- C37-C39 separate timing, benchmark orchestration, and native fault injection for measurable verification.
- C40/C41 separate documentation from final packaging so release checks consume completed consumer guidance.
