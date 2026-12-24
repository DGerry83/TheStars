# Decision Log — TheStars

## Decided by the User

| Decision | Rationale |
|---|---|
| Project name is **TheStars**. | Established by the project directory and request context. |
| Produce a general C++ and HLSL library. | Reuse beyond KSP is the primary outcome. |
| Include catalog conversion tooling. | Existing HYG-to-binary scripts are part of the required product. |
| Include a standalone DirectX generator with Dear ImGui. | Supplies preview, generation, save/load, validation, profiling, and cubemap export outside a game. |
| Viewport navigation uses right-mouse-button look. | Explicit interaction requirement. |
| Duplicate the useful KSP starfield settings UI. | Preserves familiar generation and rendering controls. |
| Emphasize real stars and configurable presentation. | This is the product's primary value proposition. |
| The embeddable real-time rendering library is the primary product. | A developer adding the Cinematic Shaders starfield to another game or real-time renderer is the defining consumer scenario. |
| The generator consumes the same public API as an external game. | It serves as reference integration, authoring environment, and validation/profiling tool without defining the library's architecture. |
| Integration documentation and a minimal external-consumer example are in scope. | The library must be usable in another project independently of the generator. |
| Catalog types, generation, coordinate/color utilities, HLSL, and rendering contracts must be independently adaptable. | A rendering-framework project such as Fallout 4 Community Shaders can selectively reuse the useful parts through its own integration layer. |
| Game-specific integrations are outside TheStars. | No Creation Engine, Fallout 4, KSP, or Unity code is needed to make the reusable components available. |
| Initial toolchain is C++20, MSVC/CMake, D3D11 Shader Model 5.0, and Python 3.11+. | Matches the source renderer and installed development environment; the core remains platform-independent. |
| The initial generator targets Windows 10/11 x64. | Matches the DirectX/Win32 generator requirement. |
| Read legacy `STRC` v4-v6 and export v6. | Preserves existing catalog compatibility without a KSP runtime dependency. |
| Persist versioned JSON settings and restore the previous generator session. | Provides reproducible previews and a practical authoring workflow. |
| MVP includes the full external-integration and generator workflows. | Catalog conversion, real-sky preview, procedural generation, save/reload, six-face export, and CPU/GPU timing are all required for the first complete release. |
| Names, constellations, packed cubemaps, and additional graphics backends are deferred. | Keeps the initial release focused on the reusable renderer and authoring path. |
| Core owns platform-independent catalog, generation, coordinate/color, and validation logic using only C++20's standard library. | Supports reuse without graphics or operating-system dependencies. |
| Application services own conversion, generation jobs, persistence, and export orchestration. | Keeps use-case coordination separate from domain logic and platform integrations. |
| Infrastructure owns D3D11/HLSL, file formats, Win32, Dear ImGui, and image encoding. | Enforces dependency direction and allows selective reuse. |
| The generator uses Win32, D3D11, and Dear ImGui through public library interfaces. | Makes it a reference consumer rather than a privileged integration. |
| `STRC` v4-v6 uses checked decoding; v6 remains the catalog export format. | Preserves compatibility while adding robust validation. |
| A separate versioned JSON generation recipe stores every procedural parameter. | Supplies full reproducibility without overloading legacy catalog fields. |
| Conversion tools use only Python's standard library and explicit input paths. | Keeps setup simple and removes fixed source-repository paths. |
| PNG export uses Windows Imaging Component; DirectXTex is conditional on future DDS support. | Avoids unnecessary dependencies. |
| Procedural generation runs on demand on a worker with latest-request-wins result publication. | Keeps the viewport responsive during expensive catalog changes. |
| Rendering and D3D11 calls remain on the renderer owner thread; render settings update immediately. | Gives integrations an explicit threading contract. |
| Default catalog size is 50,000; UI maximum 100,000; validated API maximum 500,000. | Matches useful source ranges while defining a tested upper bound. |
| Benchmarks cover 1080p/4K, generation CPU time, frame time, and per-pass GPU time. | Produces measurable reference-hardware results without universal FPS claims. |
| Settings use atomic JSON writes under `%APPDATA%/TheStars`; catalogs and exports use user-selected paths. | Supports safe previous-session restoration without registry dependency. |
| Library initialization, rendering, export, and resource lifetime are explicit and caller-controlled. | Supports existing renderers without hidden device acquisition or global lifecycle. |
| Generator starts with a valid restored session or bundled real-sky catalog. | Provides an immediate useful preview while retaining explicit user actions. |
| Catalog, generation, and export have independent states; the previous valid catalog remains visible during jobs and failures. | Keeps the authoring workflow responsive and preserves known-good output. |
| Public domain types include catalog/star/metadata, separate generation/render settings, camera/target, statistics, and export request. | Makes the reusable contracts explicit and independently adaptable. |
| Star IDs become stable source-record IDs with legacy Hipparcos/hero mappings preserved. | Supports HYG and procedural catalogs without Hipparcos-only public semantics. |
| Apparent visual magnitude is the canonical brightness field. | Approved with the Phase 3 algorithm contract; matches actual source data and generation. |
| Angular arcminute PSF is the default; legacy screen-pixel sizing remains available. | Implements the documented physical behavior while retaining Cinematic Shaders visual compatibility. |
| Additive-blended star primitives replace racy compute read-modify-write accumulation. | Preserves Gaussian flux while correctly accumulating overlapping stars. |
| Tonemapping, gamma, extinction, and dimming are explicit renderer options. | Supports both the standalone presentation and linear-HDR engine integration. |
| Invalid inputs do not replace the active catalog; validation includes finite/unit directions, ranges, and checked sizes. | Prevents partial state and makes malformed-data behavior predictable. |
| Empty valid catalogs render an empty sky. | Gives an explicit, useful boundary behavior. |
| Expected I/O and validation failures return result errors; logging is an optional callback; file replacement is atomic. | Keeps error handling under consumer control. |
| Device removal is reported and requires caller-directed renderer recreation. | Matches caller-owned graphics lifetime. |
| A complete recipe and algorithm version define deterministic output; new recipes use fixed PCG and integer hashes with golden vectors. | Supports reproducible procedural skies and controlled algorithm evolution. |
| Bit-exact legacy procedural regeneration is deferred; legacy catalog import remains supported. | Preserves existing skies without constraining the new deterministic generator to unstable transcendental hashes. |
| Generator executable is `TheStarsGenerator.exe`; RMB-drag looks, wheel adjusts 20-100° FOV, Esc releases, Home resets, F1 toggles UI, Ctrl+O/Ctrl+S load/save. | Supplies an explicit minimal navigation and shortcut contract. |
| Default window is 1600x900 (minimum 1024x640), with 28px menu, 24px status bar, and resizable 380px right panel. | Keeps a large preview alongside compact settings. |
| Right panel has `Starfield`, `Export`, and `Performance` tabs; Starfield preserves source section ordering. | Retains familiar controls while separating export and profiling. |
| Native file dialogs and destructive confirmations are required. | Provides predictable desktop file behavior. |
| Approved UI palette: viewport `#000000`, panel `#161A1F`, widgets `#252B33`, hover `#35404C`, active `#4A6472`, text `#E6EAF0`, muted `#9AA4B2`, accent `#9ACD32`, warning `#FFB454`, error `#FF6B6B`, success `#67C587`, border `#303944`. | Establishes exact, testable visual tokens. |
| UI uses Segoe UI 16px, 28px controls, 8px spacing, 4px rounding, 1px borders, and opaque panels. | Defines consistent desktop typography and geometry. |
| Camera response is immediate; preview is vsynced; hover/modal transitions are 80/100ms; success toasts last 5s and errors persist. | Defines interaction timing without decorative motion. |
| Status bar exposes catalog/count and generation/frame/GPU timings; exports report per-face progress. | Makes authoring and profiling feedback visible. |
| Generator supports per-monitor DPI, 100-200% scaling, keyboard navigation, visible focus, and non-color state labels. | Establishes MVP accessibility behavior. |
| Initial UI is English with centralized strings and UTF-8 paths/names. | Supports future localization without committing to translation/RTL now. |
| Bundle the full 109,400-star HYG v42 `RealSky.bin` with CC BY-SA 4.0 attribution and approved rotation. | Makes the real sky immediately available and preserves data provenance. |
| Ship HLSL source, compiled SM 5.0 blobs, default JSON/schema, original synthetic test fixtures, and license notices. | Supports both direct integration and selective adaptation with testable content. |
| Use system Segoe UI and no custom icon font, sky textures, models, audio, or custom cursors. | Keeps asset dependencies focused on the starfield. |
| Synthetic data is test-only and never represented as real sky; missing default data produces an actionable error. | Preserves data provenance and clear product behavior. |
| Reuse source starfield labels with general terminology (`Catalog Rotation`, `Hero Star Count`) and remove `Wild West` wording. | Retains familiarity while presenting a general technical library. |
| The generator always renders the active sky and has no enable/disable starfield toggle. | Hiding the only rendered content is not useful in the standalone tool; external consumers control whether to call the renderer. |
| Add centralized menu, generation, export, performance, status, confirmation, about, and error strings. | Supplies a complete maintainable UI string inventory. |
| UI voice is concise, neutral, technical sentence case with real units and actionable errors. | Matches the library and authoring-tool audience. |
| All setting defaults, ranges, option mappings, and export/application values in Q37 are approved. | Establishes the complete configuration contract for Section 9 of the design specification. |
| Red-giant frequency uses direct 0-1 semantics; new angular and legacy pixel PSF modes have separate values. | Removes source inversion ambiguity and makes compatibility behavior explicit. |
| Standalone extinction/dimming controls are manual preview multipliers defaulting to Off. | Avoids implying an atmospheric or solar simulation in the generator. |
| Settings and session use separate atomic JSON files under `%APPDATA%/TheStars`; optional recipes use `<Catalog>.recipe.json`. | Separates durable preferences from restorable working state and reproducibility data. |
| Distribution provides `TheStars::Core` and `TheStars::D3D11`, headers, HLSL, static libraries, Python CLI, and a versioned Windows generator ZIP. | Supports source integration, binary consumption, adaptation, and standalone authoring. |
| Initial public integration API is C++20; stable C ABI is deferred. | Keeps the first API focused while retaining a future binding path. |
| Minimum platform is Windows 10/11 x64, D3D11 FL 11.0/SM 5.0, C++20 MSVC, CMake 3.28+, SDK 10.0.22621+, Python 3.11+. | Defines a testable support matrix using available tools. |
| Renderer uses the caller-owned immediate context and saves/restores all touched D3D11 state. | Prevents integration side effects and clarifies threading. |
| WARP is used for correctness testing only. | Performance claims require hardware GPU measurements. |
| Releases use SemVer 2.0 and `vX.Y.Z` tags; schemas and algorithms have independent integer versions. | Supports controlled updates and reproducibility. |
| Curated `CHANGELOG.md` and integration/rendering/catalog/generation/coordinate/generator/export/performance/licensing docs are required. | Makes the reusable components consumable outside the generator. |
| Catalog publication uses immutable snapshots; ImGui capture gates viewport input; file I/O is explicit little-endian with layout checks. | Confirms native, UI, and data module constraints. |
| Use explicit state machines for catalog/generation/export modes. | Their distinct states and guarded transitions meet the State Machine condition. |
| Use repository abstractions for catalogs/settings/sessions/recipes. | Persistent load/save/query behavior meets the Repository condition and supports in-memory tests. |
| Use fixed explicit pipelines for conversion, rendering, and export. | Their ordered stages and optional bloom steps meet the Pipeline condition without implicit chain dispatch. |
| Use MVP for the Dear ImGui generator. | A passive view and presenter separate drawing from testable UI actions. |
| Use a fallible factory method for D3D11 renderer creation. | Multi-stage resource construction and validation meet the Factory Method condition. |
| Use immutable catalog snapshots and composition-root dependency injection. | Supports safe worker-to-render publication and explicit concrete dependency selection. |
| Core owns domain data/math/generation; Application owns use cases/abstractions/presenter; Infrastructure owns platform/file/rendering/UI implementations. | Enforces the approved layered architecture. |
| `TheStars::D3D11` depends directly on Core; generator composition wires Application to Infrastructure. | Keeps direct integration simple and dependency direction acyclic. |
| Cross-language layouts use documentation, static assertions, reflection where available, and golden fixtures. | Controls layout drift without premature schema-generation infrastructure. |
| Split monolithic/global responsibilities, confine platform types, centralize setting descriptors, use direct sequential calls, and profile before optimizing. | Addresses the identified architecture risks using Core Protocols §5.5-5.7. |
| Next workflow is `ProjectBootstrap.md`, followed later by `PlanImplementation.md`. | Required greenfield route after design-spec approval. |
| Use FlyByWire, starting with its router. | Required development workflow. |
| Use Conventional Commits 1.0.0 and document them in `AGENTS.md`. | Required repository procedure. |

## Established During Phase 0

| Decision | Rationale |
|---|---|
| Git branch is `main`. | Explicit modern default for the new repository. |
| Remote is private repository `https://github.com/DGerry83/TheStars`. | Created with the authenticated GitHub account; visibility can be changed later. |
| Cinematic Shaders is a read-only source reference. | Avoids accidental changes to the existing KSP project. |
| No HYG CSV, binary catalog, shader binary, or Cinematic Shaders code has been copied yet. | Extraction scope, attribution, and behavior contracts must be specified first. |

## Proposed, Not Yet Approved

| Proposal | Reason / tradeoff |
|---|---|
| Keep a portable catalog/generation core, a D3D11 renderer, Python conversion tools, and a Win32/D3D11/Dear ImGui generator as separate components. | Accepted in Phase 1. Makes the real-sky data and generation usable without Windows or a GPU while matching the requested standalone preview. |
| Use MIT for original library code and retain CC BY-SA 4.0 for HYG-derived catalogs. | Matches the source repository's stated licensing; final license files still need review. |

## Open Decisions

- Exact MVP boundary and initial release audience.
- Whether the first release must match Cinematic Shaders output pixel-for-pixel or only behaviorally.
- Public API shape: C++ only, stable C ABI, or both.
- Catalog format evolution and whether names/JSON sidecars belong in the initial library.
- Required export formats: PNG, DDS, EXR/HDR, and whether a packed cubemap is required in addition to six faces.
- Performance targets, maximum catalog size, supported GPU feature level, and profiling depth.
- Settings file format and UI layout/theme details.
