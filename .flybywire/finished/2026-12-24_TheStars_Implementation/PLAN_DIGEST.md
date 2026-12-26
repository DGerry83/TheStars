# Plan Digest: TheStars Implementation

## Date: 2026-12-24

## Source Plan

`.flybywire/finished/2026-12-24_NewProject_TheStars/IMPLEMENTATION_PLAN.md`

Approved design: `.flybywire/finished/2026-12-24_DesignSpec_TheStars/DESIGN_SPEC.md`.

### Goals

1. Preserve the verified build pipeline and entry-point smoke behavior.
2. Establish canonical catalog, settings, math, result, and validation contracts.
3. Read `STRC` v4-v6 and write checked v6 catalogs with golden fixtures.
4. Convert HYG v42 into the attributed full real-sky catalog with validation tools.
5. Generate deterministic procedural catalogs from complete versioned recipes.
6. Render real-time stars through an external caller-owned D3D11 integration.
7. Support both star-size modes, bloom paths, tonemapping/output options, and native safety contracts.
8. Export six correctly oriented PNG cubemap faces with optional recipes.
9. Provide the interactive Win32/Dear ImGui real-sky generator and persistence UI.
10. Execute responsive newest-request-wins procedural authoring.
11. Provide CPU/GPU profiling, benchmarks, allocation/leak checks, and device-removal recovery.
12. Complete documentation, licensing, clean-consumer verification, and release packaging.

### Project Invariants

1. Core uses only the C++20 standard library and contains no platform, graphics, UI, KSP, Unity, or game-specific dependency.
2. `STRC` v4-v6 import remains checked and little-endian; v6 export remains compatible; complete procedural inputs live in versioned JSON recipes.
3. Generation output is deterministic for a complete recipe plus algorithm version; stale worker results never publish.
4. D3D11 objects are caller-owned; renderer calls use the immediate context on the owner thread; all touched state is restored; no global OS state or steady-state render heap allocation is permitted.
5. Dependencies are immutable pins; HYG-derived data retains CC BY-SA 4.0 notices; Conventional Commits govern all commits.

### Structural Sections

| Section | Summary | Files/Records Touched | Risk Level |
|---|---|---|---|
| 1. Overview | Platform, distribution, dependencies, MVP | Root build/docs/package files | Medium |
| 2. State Model | Catalog, star, settings, recipe, session, jobs, export, errors | `include/TheStars/Core/`; application state headers | High public contracts |
| 3. Responsibilities | Fifty single-responsibility components | `src/Core/`, `src/Application/`, `src/Infrastructure/`, `tools/` | High breadth |
| 4. Data Flow | Conversion, rendering, generation, export, persistence | Pipelines and immutable snapshot handoffs | High threading/rendering |
| 5. Interfaces | Twelve application boundaries plus direct D3D11 API | Repository, renderer, encoder, executor, clock, dialog, diagnostics interfaces | High public/integration contracts |
| 6. Patterns | State, repository, pipeline, MVP, factory, snapshots, composition | Session modules and generator composition | Medium |
| 7. Structure | Complete source/test/asset/document tree | All planned new files; root CMake targets | High scope |
| 8. Dependencies | MSVC/CMake/SDK, ImGui, JSON, WIC, Python, HYG | `cmake/dependencies.cmake`; notices; tool manifests | Medium |
| 9. Milestones | Twelve sequential verified milestones | Chunk groups G1-G12 | High sequencing |
| 10. Assumptions | Private repository, licenses, pins, hardware reporting | Documentation and release process | Low |

### Files Requiring Changes

The complete per-file inventory and mapping are in Source Plan Section 7. The major work surfaces are:

| File / Directory | Change Type | Plan Section | Depends On |
|---|---|---|---|
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | Modify | 1, 7, 8 | G1 verified |
| `include/TheStars/Core/` | Add public contracts | 2, 5 | G1 |
| `include/TheStars/D3D11/` | Add renderer contracts | 2, 5 | G2, G5 |
| `src/Core/` | Add domain implementation | 2, 3 | G1 |
| `src/Application/` | Add use cases and interfaces | 3-5 | G2 |
| `src/Infrastructure/Catalog/` | Add checked `STRC` persistence | 3, 5 | G2 |
| `tools/`, `tests/Python.Tests/` | Add HYG conversion/validation | 3, 4, 8 | G3 |
| `assets/catalogs/RealSky.bin` | Add derived binary through converter | 4, 8 | G4 converter |
| `src/Infrastructure/Rendering/D3D11/`, `shaders/` | Add renderer and HLSL | 3-5 | G5 |
| `examples/MinimalD3D11/` | Add external consumer | 2, 7 | G6 renderer |
| `src/Infrastructure/Export/` | Add WIC export | 3-5 | G7 |
| `src/Infrastructure/Generator/`, `src/main.cpp` | Add interactive reference consumer | 3-6 | G8 |
| `src/Infrastructure/Persistence/` | Add JSON repositories | 3-5 | G2 |
| `tests/` | Add layered tests and golden data | 9 | Each implementation chunk |
| `docs/`, `README.md`, `CHANGELOG.md` | Add consumer/user/release guidance | 1, 10 | Feature milestones |

### New Schema / Assets

| Key | Type | Purpose | Defined In Plan Section |
|---|---|---|---|
| `CatalogId` | Value object | Immutable catalog identity | 2 |
| `SourceRecordId` | Origin + uint64 value | Stable star identity with legacy mapping | 2 |
| `GenerationSettings` / `GenerationRecipe` | Value objects | Complete deterministic generation contract | 2 |
| `RenderSettings` / `Camera` | Value objects | External renderer inputs | 2 |
| `SessionState` / `ApplicationSettings` | Persistent documents | Previous-session restoration and preferences | 2 |
| `settings.schema.json` | JSON Schema | Application-settings validation | 7 |
| `session.schema.json` | JSON Schema | Session validation | 7 |
| `recipe.schema.json` | JSON Schema | Complete recipe validation | 7 |
| `default_settings.json` | JSON defaults | Documented startup values | 7 |
| `RealSky.bin` | `STRC` v6 binary | Full attributed 109,400-star HYG catalog | 4, 7 |
| `synthetic_stars.csv` | CSV fixture | Deterministic conversion tests | 7 |
| `minimal_v4/v5/v6.bin` | Golden binaries | Legacy compatibility tests | 7 |
| `default.recipe.json` | Golden recipe | Deterministic generation tests | 7 |
| HLSL shaders and DXBC blobs | Source/generated GPU assets | Star splat, bloom, output, cubemap rendering | 7 |

### External Dependencies

| Dependency | Required? | How Verified |
|---|---|---|
| MSVC 19.51 / Visual Studio 18 | Yes for initial native builds | Bootstrap Debug/Release builds passed |
| CMake 4.3.1 bundled | Yes | Configure, build, install, external-consumer checks passed |
| Windows SDK 10.0.26100.0 | Yes | Selected by CMake; `fxc`/`dxc` on `PATH` |
| Python 3.14.0 | Yes for tools/tests | CTest Python smoke passed; meets 3.11+ |
| Dear ImGui v1.93.1 | Generator only | Latest-release tag resolved through GitHub API; pin before use |
| nlohmann/json v3.12.0 | Infrastructure only | Latest-release tag resolved through GitHub API; pin before use |
| WIC / D3D11 feature level 11.0 | Yes on Windows | Platform APIs available; renderer tests scheduled in G6-G8 |
| HYG v42 CSV | Yes for real-sky conversion | Source CSV exists; existing 109,400-star binary validated |
| Cinematic Shaders source | Reference only | Local repository read; no source modification required |
| RenderDoc | Optional | Host integration available; not a build/runtime dependency |

### Prerequisite Verdict

- Approved plan, design, and frozen bootstrap gates are present.
- Required source repositories and HYG input are accessible.
- Build tools and shader compilers are available.
- Dependency sources are reachable and versions resolved.
- No schema migration tooling is required because the new project creates its schemas explicitly.
- Existing `main` is clean and all bootstrap gates passed.

### Risk Flags

- Public Core/D3D11 API design is Critical Path and must stabilize before dependent chunks.
- Cross-language C++/HLSL/Python layouts require golden fixtures, static assertions, and shader checks.
- The additive star renderer intentionally replaces the source's racy compute accumulation; visual and performance comparisons are required.
- Worker generation introduces cancellation, immutable ownership, and owner-thread publication requirements.
- D3D11 state restoration and partial-construction rollback require failure-path tests, including device removal.
- Full HYG data carries CC BY-SA 4.0 obligations independent of MIT code licensing.
- The twelve-milestone scope is large; each milestone requires one or more small chunks and a verified checkpoint before successor work.
- Interface targets from bootstrap become concrete libraries incrementally; consumer package tests must remain green through those changes.

### Open Questions

None. Any newly discovered contradiction will be recorded in `IMPEDIMENTS.md` and stop the affected chunk rather than being guessed around.
