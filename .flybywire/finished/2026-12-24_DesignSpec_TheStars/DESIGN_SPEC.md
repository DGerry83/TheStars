# Design Specification: TheStars

## 1. Overview

### 1.1 Project Name

TheStars. The standalone authoring application is TheStars Generator.

### 1.2 One-Sentence Pitch

TheStars is an embeddable real-time C++ and HLSL library for rendering the real sky and deterministic procedural starfields, with reusable rendering components and a standalone generator for authoring, validation, profiling, and cubemap export.

### 1.3 Target Platform & Runtime

- **Core library**: platform-independent C++20 using only the standard library. The initial verified compiler is MSVC; platform independence describes dependency boundaries, not a claim of tested non-Windows releases.
- **D3D11 library**: Windows 10/11 x64, D3D11 feature level 11.0, Shader Model 5.0, caller-owned immediate device context.
- **Generator**: Windows 10/11 x64, Win32, D3D11, Dear ImGui, Windows Imaging Component.
- **Build**: CMake 3.28+, MSVC with C++20, Windows SDK 10.0.22621+.
- **Catalog tools**: Python 3.11+, standard library only.
- **Initial public integration API**: C++20. A stable C ABI is deferred.

### 1.4 Distribution

The source distribution provides CMake targets `TheStars::Core` and `TheStars::D3D11`, public headers, HLSL source, static libraries, conversion/validation tools, tests, examples, and documentation.

The standalone package is `TheStarsGenerator-<version>-win-x64.zip`. It can be extracted to any user-writable directory and contains:

```text
TheStarsGenerator.exe
assets/catalogs/RealSky.bin
LICENSE
DATA_LICENSE.txt
THIRD_PARTY_NOTICES.md
README.md
```

Shader blobs are embedded in the renderer library; HLSL source remains available in source and development packages. Generator settings and sessions are stored under `%APPDATA%/TheStars`. Catalogs and exports use user-selected paths.

---

## 2. Design Intent

### 2.1 Core Experience

A rendering developer can add real-sky or procedural stars to an existing real-time project by supplying a catalog, camera, settings, D3D11 device/context, and render target. The renderer has explicit ownership and threading rules, preserves caller state, and supports linear HDR integration.

A rendering-framework author can selectively adapt catalog structures, generation algorithms, coordinate/color utilities, HLSL, binary fixtures, and rendering contracts without using the generator. This supports integrations such as replacing a static star dome while keeping engine-specific code in the consuming project.

A technical artist can open TheStars Generator, inspect the full real sky immediately, adjust its presentation, generate a reproducible procedural sky, save/load catalogs and recipes, export six cubemap faces, and inspect performance. The generator always renders the active sky and uses the same public library interfaces as an external consumer.

### 2.2 Success Criteria

The MVP is successful when all of the following are demonstrated from a clean checkout:

1. A minimal external consumer initializes `TheStars::D3D11` with its own device/context and renders a real-sky catalog using its own camera and render target.
2. The external consumer can use linear HDR output, change render settings, and continue its own rendering with all touched D3D11 state restored.
3. HYG v42 CSV converts into a validated catalog with reproducible counts and diagnostics.
4. The generator loads and previews the bundled 109,400-star real sky.
5. The generator creates a deterministic procedural catalog from a complete versioned recipe, saves it, reloads it, and reproduces the same result.
6. The generator exports six correctly oriented 1024×1024 PNG cubemap faces and can save the associated generation recipe.
7. CPU generation, frame, total GPU, and per-pass GPU timings are visible and recorded by benchmark scenarios.
8. Legacy `STRC` v4–v6 catalogs load without KSP, Unity, or Cinematic Shaders; v6 export remains available.
9. All automated tests, shader compilation checks, documentation checks, and packaging checks pass.

### 2.3 Inspiration & References

- Cinematic Shaders at `C:\Users\Matt\source\repos\CinematicShaders`, especially its HYG tools, starfield settings UI, native renderer, and cubemap support.
- `CinematicShaders/screenshots/KerbinStarfieldUISS.png` and `KerbinStarfieldGeneratedSciFi.png` for settings grouping and visual presentation.
- HYG Database v42 by Astronexus, including Hipparcos identifiers and ESA/Hipparcos provenance.
- Tiffany352's Godot Starlight project for starfield/PSF inspiration credited by Cinematic Shaders.
- [Fallout 4 Community Shaders](https://github.com/northaxosky/fallout4-community-shaders) as an example of a rendering-framework consumer that may selectively adapt reusable components. No Creation Engine or Fallout 4 code is included.

---

## 3. Scope

### 3.1 In Scope

- Canonical catalog, star, metadata, settings, camera, render-target, statistics, and export-request types.
- Portable validation, coordinate/color utilities, and deterministic CPU procedural generation.
- Checked `STRC` v4–v6 import, v6 export, and complete versioned JSON generation recipes.
- HYG v42 CSV conversion and catalog validation CLIs with source-line diagnostics.
- Instance-owned D3D11 renderer with angular and legacy-pixel Gaussian star sizing, correct additive accumulation, classic and soft bloom, optional ACES, linear/sRGB output, and caller-controlled extinction/dimming.
- Explicit D3D11 state preservation, owner-thread rendering, resource rollback, and device-removal reporting.
- Standalone Win32/D3D11/Dear ImGui generator using the public library API.
- Catalog save/load/new/save-as/delete, read-only protection, procedural authoring, session restoration, and settings persistence.
- Six-face PNG export and per-face progress.
- CPU/GPU profiling, benchmark scenarios, and reference-hardware reporting.
- Full attributed HYG v42 real-sky catalog.
- Expanded HYG v42 + non-Hipparcos Tycho-2 CSV and nested 250k/400k catalogs, with separate CC BY-NC 3.0 IGO noncommercial terms.
- Integration documentation, reusable HLSL/data contracts, and a minimal external-consumer example.
- Unit, golden-data, shader, rendering, integration, failure-path, and packaging tests.

### 3.2 Out of Scope

- KSP, Unity, Creation Engine, Fallout 4, or other game-specific integrations.
- Kartographer, STAR console, star naming, constellation metadata, gameplay overlays, navball assets, and game audio.
- Additional graphics APIs, deferred D3D11 contexts, and non-Windows generator builds.
- Stable C ABI and language bindings.
- Packed cubemap, DDS, EXR/HDR, and screenshot formats other than the specified PNG face export.
- Bit-exact regeneration of legacy Cinematic Shaders procedural seeds. Existing skies are preserved through catalog import.
- Gamepad input, camera translation, translation catalogs, right-to-left layout, screen-reader support, and a separate high-contrast theme.
- Universal frame-rate promises across hardware.

### 3.3 Minimum Viable Product (MVP)

The MVP is the complete library-to-generator workflow in Section 2.2. It includes the portable core, D3D11 renderer, real-sky data, conversion/validation tools, external-consumer example, interactive generator, complete save/load/recipe behavior, six-face PNG export, profiling, documentation, and automated verification. A renderer without integration documentation or a generator without export/profiling does not satisfy the MVP.

### 3.4 Deferred / Future Work

- Additional graphics backends and tested non-Windows packages.
- Stable C ABI and other language bindings.
- Packed cubemaps and additional image formats; DirectXTex is evaluated only if DDS work begins.
- Names, constellations, selection, and searchable catalog metadata.
- Legacy procedural algorithm emulation for bit-exact regeneration.
- Localization, right-to-left layout, screen-reader support, high-contrast theme, gamepad input, and camera translation.
- Higher-level atmospheric or solar simulations beyond caller-controlled preview factors.

---

## 4. Technical Architecture

### 4.1 Technology Stack

| Layer | Technology | Purpose |
|---|---|---|
| Core | C++20 standard library | Catalogs, settings, math, validation, deterministic generation; no OS/GPU dependencies |
| Application | C++20 | Use cases, immutable snapshot publication, worker jobs, repositories, export orchestration, MVP presenter |
| Catalog/settings infrastructure | Checked binary I/O, JSON | `STRC` compatibility and versioned settings/session/recipe persistence |
| JSON implementation | `nlohmann/json` `v3.12.0` single-header library in Infrastructure only | Robust UTF-8 JSON parsing and serialization without exposing a JSON dependency in Core or public domain types |
| Renderer | D3D11, HLSL Shader Model 5.0 | Real-time star splatting, bloom, tonemapping, output transforms, GPU timing |
| Shader build | `fxc` from Windows SDK | Compiled SM 5.0 blobs and compile-time validation |
| Generator shell | Win32 | Window, input, native dialogs, DPI, application lifetime |
| Generator UI | Dear ImGui `v1.93.1` | Starfield, export, and performance views |
| PNG encoding | Windows Imaging Component | Six-face PNG output without an image-library dependency |
| Catalog tools | Python 3.11 standard library | HYG conversion, validation, reproducible reports |
| Tests | CTest, small native test executables, Python `unittest`, D3D11/WARP where appropriate | Mechanical verification without a required third-party test framework |

### 4.2 Data Sources

- **HYG v42 CSV**: supplied by explicit path to the conversion CLI. Required fields are `id`, `hip`, `x`, `y`, `z`, `mag`, `ci`, `dist`, `proper`, and `spect`. Conversion occurs only when invoked.
- **Bundled real-sky catalog**: `assets/catalogs/RealSky.bin`, derived from HYG v42, loaded on first launch or when selected.
- **Catalog files**: explicit user/consumer paths; checked `STRC` v4–v6 decoding.
- **Generation recipes**: optional JSON files containing all generation values and an algorithm version.
- **Settings/session**: JSON loaded at generator startup and saved atomically on clean exit or explicit actions.
- **Runtime inputs**: immutable catalog snapshot, camera basis/FOV, render settings, target dimensions, and caller-owned D3D11 objects supplied per integration contract.

HYG conversion normalizes XYZ direction, negates Y to match the established sky orientation, derives apparent visual magnitude and color/temperature, filters invalid rows, sorts brightest-first, and reports accepted/rejected counts. The converter has no fixed repository-relative input path and produces no Polaris debug catalog by default.

### 4.3 Update Cadence & Performance

- Rendering occurs only when the consumer calls the renderer, normally once per frame.
- Render-setting changes take effect on the next render without catalog regeneration.
- Procedural generation is on demand on a worker thread. Editing generation settings marks a pending recipe; Generate starts work. Cooperative cancellation and request IDs discard stale work. Only the newest completed snapshot can become active.
- Catalog publication and every D3D11 call occur on the renderer owner thread.
- UI uses continuous vsynced rendering by default; input capture follows Dear ImGui mouse/keyboard flags.
- Defaults/limits: 50,000 procedural stars; UI 1,000–100,000; API validated maximum 500,000.
- Benchmarks cover 1080p and 4K, representative 50k/100k/500k catalogs, both bloom modes, and both star-size modes. Reports include hardware, driver, CPU generation time, frame time, total GPU time, and per-pass timings.
- WARP is used for correctness only. Hardware GPU results are published as measurements rather than universal FPS guarantees.
- Steady-state render calls perform no heap allocation. Resources and profiling storage are created or resized on initialization, target resize, catalog publication, or settings changes that require different resources.

### 4.4 Persistence

- `%APPDATA%/TheStars/settings.json`: schema version, export defaults, UI scale, vsync, GPU timing preference, and window preferences.
- `%APPDATA%/TheStars/session.json`: schema version, camera yaw/pitch/FOV, active catalog path, rotation, render settings, generation settings, and recipe/algorithm versions.
- `<Catalog>.recipe.json`: optional complete generation recipe accompanying a saved catalog.
- `STRC` v6 catalog export retains its legacy-compatible fields. The JSON recipe stores parameters omitted by that format.
- All writes use a temporary file, flush/close validation, and atomic replacement. Failure preserves the previous file and active session.
- Missing settings use Section 9 defaults. Invalid session paths produce a diagnostic and the bundled real-sky fallback. Unknown newer schema versions are reported rather than silently misread.

### 4.5 Pattern Selection

| Problem / Concern | Selected Pattern | Justification ("Use When" match) |
|---|---|---|
| Catalog/generation/export modes | State Machine | Distinct states have guarded transitions and different permitted actions |
| Persistent catalogs/settings/recipes | Repository / Data Access | Load/save/query behavior is abstracted for file infrastructure and in-memory tests |
| Conversion/render/export stages | Fixed Pipeline | Ordered stages have explicit inputs/outputs; bloom stages vary by settings |
| Dear ImGui presentation | Model–View–Presenter | Passive view displays read-only state and routes actions to testable presenter logic |
| Fallible multi-stage D3D11 construction | Factory Method | Shader/buffer/state creation can fail and requires complete rollback |
| Worker-to-render catalog handoff | Immutable Snapshots | Completed catalogs have clear ownership and atomic snapshot replacement |
| Concrete dependency selection | Composition Root | Generator startup constructs infrastructure and injects it into application services |

Core depends only on the standard library. Application depends on Core and its own abstractions. Infrastructure depends on Core and implemented Application abstractions. `TheStars::D3D11` depends directly on Core so external consumers need no generator services. The generator composition root is the only location that selects concrete Win32, D3D11, WIC, JSON, and ImGui implementations.

---

## 5. Mechanics & Behavior

### 5.1 Activation & Triggers

`D3D11Renderer` creation explicitly receives caller-owned D3D11 objects and embedded shader resources. The caller supplies a render target and immutable catalog snapshot, then invokes rendering. The library does not acquire devices from arbitrary textures, install hooks, change DLL search paths, alter working directories, mutate environment variables, or access the registry.

The generator starts by restoring a valid previous session. Otherwise it loads the bundled real-sky catalog. Missing default data produces an actionable error while New/Generate remains available. Load, Save, Save As, Generate, recipe operations, and Export are explicit actions. The generator always renders the active catalog; no enable/disable starfield toggle exists.

Renderer destruction releases all owned resources. Device removal places the renderer in an error state requiring caller-directed recreation.

### 5.2 State Machine

**Catalog state**:

- `Empty → Loading` on load; `Empty → Ready` on successful new/generated catalog publication.
- `Loading → Ready` on validated success; `Loading → Error` on failure.
- `Ready → Loading` for replacement; `Ready → Empty` only for an explicit clear/new-empty action.
- `Error → Loading` on retry. The last valid snapshot remains separately available for rendering after any failure.

**Generation state**:

- `Idle → Pending` when generation values differ from the active recipe.
- `Pending → Running` on Generate; `Pending → Idle` when values return to the active recipe.
- `Running → Idle` on accepted success or reported failure.
- `Running → Pending` when a newer request supersedes current work. Cooperative cancellation stops at safe points; stale results never publish.

**Export state**:

- `Idle → Running` on valid Export; `Running → Complete` after all six files and optional recipe commit.
- `Running → Error` on any failure; `Complete/Error → Idle` on dismissal or the next request.
- An export request captures an immutable catalog and settings snapshot, so later edits cannot change an in-progress export.

**Renderer lifetime**: `Uninitialized → Ready → DeviceRemoved` on device loss; `Ready/DeviceRemoved → Destroyed` on teardown. A removed device requires a new renderer instance.

### 5.3 Core Algorithms

**Catalog model**: Each record has an origin-qualified stable source-record ID, optional distance in parsecs, spectral type, flags, unit direction, apparent visual magnitude, linear RGB, and temperature. Hipparcos IDs and hero flags map to/from legacy fields. Directional rendering has no distance attenuation or observer translation.

**Coordinates**: Catalog directions are right-handed unit vectors. HYG import performs the established Y negation. Catalog rotation applies X, then Y, then Z Euler rotations, with degrees at the file/UI boundary. Camera right/up/forward must be finite and orthonormal; vertical FOV is radians in the C++ camera API and degrees in the UI. Pixel coordinates have a top-left origin. Conversion, viewport, and export use the same conventions.

**Generation**: A complete recipe and algorithm version determine output. Fixed PCG behavior and Marsaglia sampling produce directions; integer hashing drives new recipe properties. Hero stars are generated before regular stars, followed by galactic density and clustering rejection, magnitude/temperature/population rules, blackbody color, saturation, distance estimation, and magnitude sorting. Red-giant frequency is a direct 0–1 probability control. Algorithm changes that alter output increment the algorithm version.

**Color and brightness**: Ballesteros' formula maps B-V to temperature; Tanner Helland's approximation maps temperature to RGB. Apparent visual magnitude maps to flux by `10^(-0.4 × magnitude)`. Exposure multiplies flux by `2^EV`. Saturation is baked during generation, so changing it requires regeneration.

**Star splatting**: Additive-blended instanced primitives replace unordered compute read-modify-write accumulation. Each visible star projects through the camera and covers a Gaussian footprint truncated at 3.5 sigma. The PSF is normalized by `1 / (2πσ²)` and evaluated using pixel-center distance. One/one additive blending preserves overlapping contributions.

Angular mode converts arcminutes to pixels using output height and vertical FOV. Legacy mode interprets sigma directly as pixels. Both modes apply finite/range checks. Flux conservation, orientation, and overlap behavior are covered by golden render tests.

**Bloom and output**: Classic mode uses thresholded separable blur taps in the composite path. Soft HDR uses prefilter/downsample, horizontal blur, vertical blur, upscale, and composite. Bloom threshold/intensity retain the source UI mappings while storing linear values. ACES and sRGB encoding are independently selectable. External consumers can disable both to receive linear HDR. Extinction and dimming are optional caller-provided factors; standalone controls are manual preview multipliers defaulting to Off.

**Cubemap export**: Each face uses 90° vertical/horizontal FOV and square output. Face order is +X, −X, +Y, −Y, +Z, −Z. The established right/up/forward bases, including the source's +Y orientation correction, are documented in the integration guide and verified by seam tests. PNG files use suffixes `PX`, `NX`, `PY`, `NY`, `PZ`, and `NZ`.

### 5.4 Edge Cases & Failure Modes

- Invalid settings return field-specific errors; the UI marks invalid values and prevents Generate/Export until corrected.
- Minimum/maximum magnitude must preserve the hero separation range. Hero count is at most one quarter of catalog size.
- Non-finite values, invalid enum values, excessive counts, unsupported versions, malformed UTF-8, truncation, inconsistent file sizes, and directions outside documented unit-length tolerance are rejected.
- Empty valid catalogs are supported and render an empty sky.
- CSV errors report source line and field. Strict mode fails on the first invalid row; default mode skips invalid rows and reports a summary. Zero valid rows is always an error.
- Load, generation, save, and export failures preserve the last valid catalog and files. Errors include actionable codes/messages and remain visible until dismissed.
- Expected I/O, validation, and graphics failures return result types rather than throwing across the public API. Optional logging callbacks are caller-provided and must not allocate in the render hot path.
- Device removal returns a distinct error. No rendering continues until the caller destroys/recreates the renderer.
- Partial renderer initialization uses RAII and reverse-order rollback for every acquired COM/resource handle. Normal destruction releases the same resources exactly once. Scoped D3D11 state restoration covers every success and early-return path.
- No process-global OS state is changed. No per-frame heap allocation is permitted without an explicit measured design revision.

---

## 6. User Experience & Interface

### 6.1 Access Method

Launch `TheStarsGenerator.exe`. The active sky is always rendered.

| Input | Action |
|---|---|
| Right mouse drag over viewport | Immediate yaw/pitch look |
| Mouse wheel over viewport | Vertical FOV, 20–100° |
| Esc | Release mouse capture |
| Home | Reset camera orientation and FOV |
| F1 | Show/hide UI |
| Ctrl+O | Load catalog |
| Ctrl+S | Save active catalog |

Dear ImGui mouse/keyboard capture prevents viewport shortcuts from firing while the user interacts with widgets or text fields. No translation or gamepad input is provided.

### 6.2 Layout & Positioning

- Default window 1600×900; minimum 1024×640; per-monitor DPI aware.
- Top menu bar 28 px, anchored to the top and above all content.
- Bottom status bar 24 px, anchored to the bottom.
- Viewport fills all remaining client space.
- Right settings panel defaults to 380 px and resizes from 320–520 px. It is opaque and above the viewport.
- Panel tabs are `Starfield`, `Export`, and `Performance`.
- Starfield order: Star Catalog, Rendering, Main Generation, Advanced Generation.
- Modal dialogs are centered above the viewport and panel. Native file dialogs use the active generator window as owner.
- Toasts appear above the status bar at the lower-left of the viewport without covering the modal z-order.

### 6.3 Visual Design System

| Element | Color | Size/Shape | Font | Effects |
|---|---|---|---|---|
| Viewport | `#000000` | Remaining client rectangle | N/A | Star rendering only |
| Panel/modal | `#161A1F` | Opaque, 4 px rounded corners | Segoe UI 16 px | 1 px `#303944` border |
| Widgets | `#252B33` | 28 px high, 4 px rounding | Segoe UI 16 px | 1 px border |
| Hover | `#35404C` | Same geometry | Same | 80 ms transition |
| Active | `#4A6472` | Same geometry | Same | Immediate pressed state |
| Primary text | `#E6EAF0` | Left aligned, wrapping labels | Segoe UI 16 px | None |
| Muted text | `#9AA4B2` | Secondary values/help | Segoe UI 16 px | None |
| Section accent | `#9ACD32` | Section heading text | Segoe UI 16 px semibold | None |
| Warning | `#FFB454` | Text plus warning label | Segoe UI 16 px | None |
| Error | `#FF6B6B` | Text plus error label | Segoe UI 16 px | Persistent until dismissed |
| Success | `#67C587` | Text plus success label | Segoe UI 16 px | Five-second toast |
| Focus | `#E6EAF0` | 1 px visible outline | N/A | Keyboard visible |
| Standard spacing | N/A | 8 px base unit | N/A | Consistent section/control gaps |

Panels are opaque. There is no decorative glow, custom icon font, custom cursor, or sky texture.

### 6.4 Animation & Timing

Camera movement is direct with no smoothing. Preview is continuous and vsynced by default. Hover transitions last 80 ms; modal fades last 100 ms. Active jobs display an animated activity indicator and textual progress. Success toasts last five seconds. Error dialogs remain until dismissed. Export progress identifies current face and completed count.

### 6.5 Audio Feedback

Not applicable. The MVP has no audio or haptic feedback.

### 6.6 Accessibility

The generator supports per-monitor DPI, 100/125/150/200% scaling, keyboard navigation, visible focus, wrapping labels, and text labels for every color-coded state. No workflow requires animation or motion. Errors and confirmations are operable without a mouse. Screen-reader support and a separate high-contrast theme are deferred.

---

## 7. Content & Strings

### 7.1 User-Facing String Table

All UI strings are centralized under these stable IDs. Placeholders use `{name}` syntax and are substituted with locale-independent values in the English MVP.

| Context | String ID | English Text | Notes |
|---|---|---|---|
| Application | `app.title` | TheStars Generator | Window title |
| Menu | `menu.file` | File | Menu |
| Menu | `menu.view` | View | Menu |
| Menu | `menu.export` | Export | Menu |
| Menu | `menu.help` | Help | Menu |
| File | `file.loadCatalog` | Load Catalog... | Ctrl+O |
| File | `file.saveCatalog` | Save Catalog | Ctrl+S |
| File | `file.saveCatalogAs` | Save Catalog As... | Action |
| File | `file.loadRecipe` | Load Generation Recipe... | Action |
| File | `file.saveRecipe` | Save Generation Recipe... | Action |
| File | `file.exit` | Exit | Action |
| View | `view.showUi` | Show UI | F1 |
| View | `view.resetView` | Reset View | Home |
| Export | `export.open` | Export Cubemap Faces... | Action |
| Help | `help.documentation` | Documentation | Opens docs |
| Help | `help.about` | About TheStars | Dialog |
| Tabs | `tab.starfield` | Starfield | Settings tab |
| Tabs | `tab.export` | Export | Export tab |
| Tabs | `tab.performance` | Performance | Profiling tab |
| Section | `section.catalog` | Star Catalog | Section |
| Catalog | `catalog.active` | Active Catalog | Label |
| Catalog | `catalog.none` | (None) | Empty selection |
| Catalog | `catalog.readOnly` | Read-Only Protection | Checkbox |
| Catalog | `catalog.readOnlyPrefix` | [RO]  | Catalog list prefix |
| Catalog | `catalog.save` | Save | Button |
| Catalog | `catalog.new` | New | Button |
| Catalog | `catalog.saveAs` | Save As... | Button |
| Catalog | `catalog.openFolder` | Open Folder | Button |
| Catalog | `catalog.delete` | Delete Catalog | Button |
| Catalog | `catalog.saveAsTitle` | Save Catalog As | Dialog title |
| Catalog | `catalog.fileName` | Filename | Text field |
| Catalog | `catalog.displayName` | Display Name | Text field |
| Catalog | `catalog.defaultFileName` | MyStarfield | Default filename |
| Catalog | `catalog.defaultDisplayName` | My Starfield | Default name |
| Catalog | `catalog.load` | Load | Button |
| Catalog | `catalog.cancel` | Cancel | Button |
| Catalog | `catalog.unlock` | Unlock for Editing | Confirmation button |
| Section | `section.rendering` | RENDERING | Section |
| Rendering | `render.exposure` | Exposure | EV slider |
| Rendering | `render.exposureTip` | Exposure in EV stops. | Tooltip |
| Rendering | `render.starSoftness` | Star Softness | Sigma slider |
| Rendering | `render.starSoftnessTip` | Gaussian angular sigma in arcminutes, or legacy sigma in pixels. | Tooltip |
| Rendering | `render.starSizeMode` | Star Size Mode | Selector |
| Rendering | `render.sizeAngular` | Angular (arcminutes) | Option |
| Rendering | `render.sizeLegacy` | Legacy (pixels) | Option |
| Rendering | `render.bloomThreshold` | Bloom Threshold | Slider |
| Rendering | `render.bloomThresholdTip` | HDR values above this threshold contribute to bloom. | Tooltip |
| Rendering | `render.bloomIntensity` | Bloom Intensity | Slider |
| Rendering | `render.bloomIntensityTip` | Bloom contribution strength. | Tooltip |
| Rendering | `render.bloomMode` | Bloom Mode | Selector |
| Rendering | `render.bloomClassic` | Classic (Spiky) | Option |
| Rendering | `render.bloomSoft` | Soft HDR | Option |
| Rendering | `render.toneMapping` | Tonemapping | Selector |
| Rendering | `render.off` | Off | Shared option |
| Rendering | `render.aces` | ACES | Option |
| Rendering | `render.outputTransform` | Output Transform | Selector |
| Rendering | `render.linear` | Linear | Option |
| Rendering | `render.srgb` | sRGB | Option |
| Rendering | `render.extinction` | Atmospheric Extinction Preview | Manual slider |
| Rendering | `render.extinctionTip` | Manual preview multiplier; no atmosphere is simulated. Off disables the effect. | Tooltip |
| Rendering | `render.dimming` | Glare / Planetary Dimming Preview | Manual slider |
| Rendering | `render.dimmingTip` | Manual preview multiplier; no sun or planet is simulated. Off disables the effect. | Tooltip |
| Section | `section.catalogRotation` | CATALOG ROTATION | Section |
| Rendering | `render.rotationX` | Rotation X (Tilt) | Degrees |
| Rendering | `render.rotationY` | Rotation Y (Yaw) | Degrees |
| Rendering | `render.rotationZ` | Rotation Z (Roll) | Degrees |
| Rendering | `render.rotationTip` | Align catalog directions with the renderer's coordinate system. | Shared tooltip |
| Section | `section.mainGeneration` | MAIN GENERATION | Section |
| Generation | `generation.seed` | Catalog Seed | Integer slider |
| Generation | `generation.seedTip` | Random seed for deterministic star placement. | Tooltip |
| Generation | `generation.randomizeSeed` | Randomize Seed | Button |
| Generation | `generation.size` | Catalog Size | Integer slider |
| Generation | `generation.sizeTip` | Number of stars to generate. | Tooltip |
| Generation | `generation.minMagnitude` | Min Magnitude | Apparent visual magnitude |
| Generation | `generation.maxMagnitude` | Max Magnitude | Apparent visual magnitude |
| Generation | `generation.magnitudeTip` | Apparent visual magnitude; lower values are brighter. | Shared tooltip |
| Generation | `generation.heroCount` | Hero Star Count | Integer slider |
| Generation | `generation.heroCountTip` | Number of prominent bright stars. | Tooltip |
| Generation | `generation.mainSequence` | Main Sequence Strength | Slider |
| Generation | `generation.mainSequenceTip` | 0.0=Unconstrained, 1.0=Strict magnitude/temperature correlation. | Tooltip |
| Generation | `generation.redGiant` | Red Giant Frequency | Direct probability |
| Generation | `generation.redGiantTip` | Frequency of red-giant stars from 0 (none) to 1 (maximum). | Tooltip |
| Generation | `generation.colorSaturation` | Color Saturation | Regenerates catalog |
| Generation | `generation.colorSaturationTip` | 0.5=Realistic, 1.0=Natural, 2.0=Vivid, 4.0=Hyper-saturated. | Tooltip |
| Generation | `generation.generate` | Generate Catalog | Button |
| Generation | `generation.generating` | Generating... | Job state |
| Generation | `generation.cancel` | Cancel | Job button |
| Section | `section.advancedGeneration` | ADVANCED GENERATION | Section |
| Generation | `generation.magnitudeBias` | Brightness Distribution | Slider |
| Generation | `generation.magnitudeBiasTip` | Controls the distribution of apparent visual magnitudes. | Tooltip |
| Generation | `generation.populationBias` | Stellar Population | Slider |
| Generation | `generation.populationBiasTip` | Shift toward older/red or younger/blue stars. | Tooltip |
| Generation | `generation.clustering` | Star Clustering | Slider |
| Generation | `generation.clusteringTip` | Strength of hierarchical spatial clustering. | Tooltip |
| Section | `section.galacticStructure` | GALACTIC STRUCTURE | Section |
| Generation | `generation.discFlatness` | Disc Flatness | Slider |
| Generation | `generation.discFalloff` | Disc Falloff | Slider |
| Generation | `generation.bandBoost` | Band Boost | Slider |
| Generation | `generation.bandSharpness` | Band Sharpness | Slider |
| Generation | `generation.bulgeIntensity` | Bulge Intensity | Slider |
| Generation | `generation.bulgeWidth` | Bulge Width | Slider |
| Generation | `generation.bulgeHeight` | Bulge Height | Slider |
| Generation | `generation.bulgeSoftness` | Bulge Softness | Slider |
| Generation | `generation.bulgeNoiseScale` | Bulge Noise Scale | Slider |
| Generation | `generation.bulgeNoiseStrength` | Bulge Noise Strength | Slider |
| Generation | `generation.galacticTip` | Controls deterministic galactic distribution and shape. | Shared tooltip |
| Export | `export.title` | Export Cubemap | Tab heading |
| Export | `export.outputFolder` | Output Folder | Path picker |
| Export | `export.faceSize` | Face Size | Square resolution |
| Export | `export.fileFormat` | File Format | Selector |
| Export | `export.png` | PNG | MVP option |
| Export | `export.includeRecipe` | Include Generation Recipe | Checkbox |
| Export | `export.settings` | Export Settings | Section |
| Export | `export.start` | Export Cubemap | Button |
| Export | `export.exporting` | Exporting... | Job state |
| Performance | `performance.cpuGeneration` | CPU Generation | Milliseconds |
| Performance | `performance.frameTime` | Frame Time | Milliseconds |
| Performance | `performance.gpuTotal` | GPU Total | Milliseconds |
| Performance | `performance.starSplat` | Star Splat | Pass |
| Performance | `performance.bloomPrefilter` | Bloom Prefilter | Pass |
| Performance | `performance.horizontalBlur` | Horizontal Blur | Pass |
| Performance | `performance.verticalBlur` | Vertical Blur | Pass |
| Performance | `performance.upscale` | Upscale | Pass |
| Performance | `performance.composite` | Composite | Pass |
| Performance | `performance.catalogStars` | Catalog Stars | Count |
| Performance | `performance.visibleStars` | Visible Stars | Count |
| Performance | `performance.resolution` | Resolution | Pixels |
| Performance | `performance.fps` | Frames Per Second | Rate |
| Performance | `performance.gpuTimings` | GPU Timings | Toggle |
| Performance | `performance.reset` | Reset Statistics | Button |
| Settings | `settings.vsync` | Vsync | Toggle |
| Settings | `settings.uiScale` | UI Scale | Selector |
| About | `about.title` | About TheStars | Dialog title |
| About | `about.version` | Version {version} | Substitution |
| About | `about.projectLink` | Project repository | Link |
| About | `about.licenses` | View licenses and attribution | Link/button |
| Converter | `converter.description` | Convert an HYG v42 CSV file to a TheStars STRC catalog. | CLI help |
| Converter | `converter.input` | Input HYG v42 CSV path. | CLI option help |
| Converter | `converter.output` | Output catalog path. | CLI option help |
| Converter | `converter.name` | Catalog display name. | CLI option help |
| Converter | `converter.limit` | Keep only the brightest N stars; 0 keeps all valid stars. | CLI option help |
| Converter | `converter.strict` | Fail on the first invalid input row. | CLI option help |
| Converter | `converter.overwrite` | Replace an existing output file. | CLI option help |
| Validator | `validator.description` | Validate a TheStars or legacy STRC catalog. | CLI help |
| Validator | `validator.input` | Input catalog path. | CLI option help |

### 7.2 Notifications & Feedback Messages

| Trigger | String ID and Message |
|---|---|
| Idle | `status.ready`: `Ready` |
| No active catalog | `status.noCatalog`: `No catalog loaded` |
| Empty active catalog | `status.emptyCatalog`: `Empty catalog` |
| Load active | `status.loadingCatalog`: `Loading catalog...` |
| Save active | `status.savingCatalog`: `Saving catalog...` |
| Recipe changed | `status.generationPending`: `Generation settings changed. Generate to apply them.` |
| Load success | `status.catalogLoaded`: `Loaded {name} ({count} stars).` |
| Save success | `status.catalogSaved`: `Catalog saved to {path}.` |
| Recipe save success | `status.recipeSaved`: `Generation recipe saved to {path}.` |
| Generation success | `status.generationComplete`: `Generated {count} stars in {milliseconds} ms.` |
| Generation cancelled | `status.generationCancelled`: `Generation cancelled.` |
| Export progress | `status.exportProgress`: `Exporting face {current} of 6: {face}.` |
| Export success | `status.exportComplete`: `Exported six cubemap faces to {path}.` |
| Unlock confirmation | `confirm.unlock`: `Unlock {name} for editing? Changes affect the saved catalog only when you save.` |
| Delete confirmation | `confirm.delete`: `Delete {name}? This permanently deletes the catalog file.` |
| Export overwrite | `confirm.overwrite`: `Overwrite existing files?` |
| Generic confirmation | `common.overwrite`: `Overwrite` |
| Generic rejection | `common.cancel`: `Cancel` |
| Invalid settings | `error.invalidSettings`: `Invalid settings: {details}` |
| CSV row rejected | `error.csvRow`: `CSV row {line}: {error}` |
| CSV produced no stars | `error.csvEmpty`: `No valid stars were found in {path}.` |
| Unsupported catalog | `error.unsupportedCatalog`: `Unsupported catalog version {version} in {path}.` |
| Malformed catalog | `error.malformedCatalog`: `Catalog {path} is malformed or truncated: {error}` |
| Catalog load failure | `error.catalogLoad`: `Failed to load catalog {path}: {error}` |
| Catalog save failure | `error.catalogSave`: `Failed to save catalog {path}: {error}` |
| Recipe load failure | `error.recipeLoad`: `Failed to load generation recipe {path}: {error}` |
| Recipe save failure | `error.recipeSave`: `Failed to save generation recipe {path}: {error}` |
| Settings failure | `error.settings`: `Settings could not be read or saved: {error}` |
| Missing real-sky asset | `error.realSkyMissing`: `The bundled real-sky catalog is missing. Restore assets/catalogs/RealSky.bin or create a procedural catalog.` |
| Export invalid | `error.exportInvalid`: `Export cannot start: {details}` |
| Export failure | `error.exportFailed`: `Export failed for face {face}: {error}` |
| Device removed | `error.deviceRemoved`: `The graphics device was removed. Recreate the renderer before continuing.` |
| Renderer action | `error.recreateRenderer`: `Recreate Renderer` |
| Generic retry | `common.retry`: `Retry` |
| Conversion summary | `cli.conversionSummary`: `Converted {accepted} stars; skipped {rejected} rows.` |
| Conversion output | `cli.catalogWritten`: `Wrote {path} ({count} stars).` |
| Validation success | `cli.validationPassed`: `Validation passed: {path} ({count} stars).` |
| Validation failure | `cli.validationFailed`: `Validation failed: {path}: {error}` |
| Existing output | `cli.outputExists`: `Output exists: {path}. Use --overwrite to replace it.` |

### 7.3 Voice / Tone Guidelines

Use concise, neutral, technical sentence case. Prefer real units and explicit ranges. Errors state what failed, identify the relevant path/field where useful, and offer a valid next action. Use `real-sky`, `procedural`, and `apparent visual magnitude` consistently. Avoid Kerbal/lore language and subjective terminology such as `Wild West`.

---

## 8. Assets

### 8.1 Asset Inventory

| Asset ID | Type | File Path | Source | Format | Status |
|---|---|---|---|---|---|
| `RealSkyCatalog` | Star catalog | `assets/catalogs/RealSky.bin` | HYG v42, adapted | `STRC` v6, 109,400 stars | Required; CC BY-SA 4.0 |
| `DefaultSettings` | Configuration | `assets/config/default_settings.json` | New | JSON | Required |
| `SettingsSchema` | Schema | `assets/config/settings.schema.json` | New | JSON Schema | Required |
| `SessionSchema` | Schema | `assets/config/session.schema.json` | New | JSON Schema | Required |
| `RecipeSchema` | Schema | `assets/config/recipe.schema.json` | New | JSON Schema | Required |
| `StarShaders` | Shader source | `shaders/StarSplat.*.hlsl`, `shaders/Fullscreen.hlsl` | Adapted/new | HLSL SM 5.0 | Required |
| `BloomShaders` | Shader source | `shaders/ClassicComposite.hlsl`, `SoftPrefilter.hlsl`, `BlurX.hlsl`, `BlurY.hlsl`, `Upscale.hlsl`, `SoftComposite.hlsl` | Adapted | HLSL SM 5.0 | Required |
| `ShaderBlobs` | Compiled shaders | Embedded build artifacts; source-controlled build rules | Compiled from above | DXBC | Required; generated |
| `SyntheticCsvFixture` | Test data | `tests/data/synthetic_stars.csv` | New | CSV | Required; test-only |
| `GoldenCatalogs` | Test data | `tests/data/*.bin` | New plus license-compliant legacy fixtures | `STRC` v4/v5/v6 | Required; test-only |
| `GoldenRecipes` | Test data | `tests/data/*.recipe.json` | New | JSON | Required; test-only |
| `GeneratorScreenshots` | Documentation images | `docs/images/*.png` | Captured from TheStars Generator | PNG | Required before release |
| `CodeLicense` | License | `LICENSE` | New MIT license with relevant source attribution | Text | Required |
| `DataLicense` | Data license | `DATA_LICENSE.txt` | CC BY-SA 4.0 and HYG attribution | Text | Required |
| `ThirdPartyNotices` | Attribution | `THIRD_PARTY_NOTICES.md` | Cinematic Shaders, HYG/Astronexus, ESA/Hipparcos, Godot Starlight, Dear ImGui, nlohmann/json | Markdown | Required |
| `UiFont` | Font | Windows system Segoe UI | Operating system | System font | Required at runtime; not redistributed |

No sky textures, models, audio, music, custom cursors, or custom icon fonts are required.

### 8.2 Placeholder Policy

Synthetic data is clearly labeled and restricted to tests/examples that explicitly call it synthetic. It is never presented as the real sky. Missing real-sky data produces `error.realSkyMissing`; procedural generation remains available. Functional shaders, licensing notices, schemas, strings, and documentation screenshots must be final before release. Temporary diagnostics may exist during development but are not release strings.

---

## 9. Configuration

### 9.1 User Settings

Rendering values:

| Setting ID | Type | Default | Range | Description |
|---|---|---:|---|---|
| `render.exposure` | Float | 3.0 EV | −2 to 8 EV | Exposure applied as a power-of-two multiplier |
| `render.starSizeMode` | Enum | Angular | Angular / Legacy pixels | PSF unit interpretation |
| `render.angularSigma` | Float | 1.0 arcmin | 1–2 arcmin UI | Angular Gaussian sigma |
| `render.legacyPixelSigma` | Float | 0.5 px | 0.5–4 px UI | Legacy screen-space Gaussian sigma |
| `render.bloomThreshold` | Float | 0.08 linear | 0–0.1 linear; UI 0–10 | Bloom threshold; UI divides by 100 |
| `render.bloomIntensity` | Float | 0.5 linear | 0–2 linear; UI 0–2 | UI uses `display = sqrt(2 × linear)` |
| `render.bloomMode` | Enum | Soft HDR | Classic / Soft HDR | Bloom pipeline |
| `render.toneMapping` | Enum | ACES | Off / ACES | Tonemapping selection |
| `render.outputTransform` | Enum | sRGB | Linear / sRGB | Output encoding |
| `render.extinctionPreview` | Float | 0 (Off) | 0–2 | Manual atmospheric-extinction preview strength |
| `render.dimmingPreview` | Float | 0 (Off) | 0–2 | Manual glare/planetary-dimming preview strength |
| `catalog.rotationX` | Float | Catalog value; 0° new | 0–360° | Tilt, applied first |
| `catalog.rotationY` | Float | Catalog value; 0° new | 0–360° | Yaw, applied second |
| `catalog.rotationZ` | Float | Catalog value; 0° new | 0–360° | Roll, applied last |
| `catalog.readOnly` | Boolean | Real-sky true; new false | true/false | Generator editing protection |

Generation values:

| Setting ID | Type | Default | Range | Description |
|---|---|---:|---|---|
| `generation.algorithmVersion` | Integer | 1 | Supported versions | Output compatibility contract |
| `generation.seed` | Integer | 12,345 | 0–99,999 UI; non-negative 32-bit API | Deterministic seed |
| `generation.count` | Integer | 50,000 | 1,000–100,000 UI; API maximum 500,000 | Requested star count |
| `generation.minMagnitude` | Float | −1.0 | −2 to 3 | Minimum apparent visual magnitude |
| `generation.maxMagnitude` | Float | 10.0 | 5–12 | Maximum; must exceed minimum plus hero separation |
| `generation.heroCount` | Integer | 128 | 16–1,024 and ≤ count/4 | Prominent bright stars |
| `generation.mainSequenceStrength` | Float | 0.8 | 0–1 | Magnitude/temperature correlation |
| `generation.redGiantFrequency` | Float | 0.05 | 0–1 | Direct red-giant frequency |
| `generation.colorSaturation` | Float | 1.0 | 0.5–4 | Saturation baked into generated colors |
| `generation.magnitudeBias` | Float | 0.25 | 0.02–0.5 | Brightness distribution |
| `generation.populationBias` | Float | 0.0 | −1 to 1 | Old/red versus young/blue bias |
| `generation.clustering` | Float | 0.6 | 0–1 | Hierarchical clustering strength |
| `generation.discFlatness` | Float | 0.85 | 0–1 | Galactic disc flatness |
| `generation.discFalloff` | Float | 3.0 | 0.5–10 | Disc density falloff |
| `generation.bandBoost` | Float | 0.0 | 0–10 | Central band boost |
| `generation.bandSharpness` | Float | 20 | 1–50 | Band core sharpness |
| `generation.bulgeIntensity` | Float | 5.0 | 0–20 | Bulge strength |
| `generation.bulgeWidth` | Float | 0.50 | 0.01–1.57 | Bulge angular width parameter |
| `generation.bulgeHeight` | Float | 0.50 | 0.01–1 | Bulge angular height parameter |
| `generation.bulgeSoftness` | Float | 0.0 | 0–1 | Bulge edge softness |
| `generation.bulgeNoiseScale` | Float | 20.0 | 0–100 | Bulge noise scale |
| `generation.bulgeNoiseStrength` | Float | 0.0 | 0–1 | Bulge noise strength |

Export/application values:

| Setting ID | Type | Default | Range | Description |
|---|---|---:|---|---|
| `export.faceSize` | Integer enum | 1024 | 256, 512, 1024, 2048, 4096 | Square face resolution |
| `export.format` | Enum | PNG | PNG | MVP output format |
| `export.fov` | Float constant | 90° | Fixed | Cubemap face FOV |
| `export.faceSuffixes` | String list | PX/NX/PY/NY/PZ/NZ | Fixed | Output naming |
| `export.includeRecipe` | Boolean | true | true/false | Save complete recipe with faces |
| `export.outputFolder` | Path | Last used; otherwise Documents/TheStars/Exports | Writable directory | Destination |
| `performance.gpuTimings` | Boolean | true | true/false | GPU timestamp collection |
| `application.vsync` | Boolean | true | true/false | Present synchronization |
| `application.uiScale` | Enum | 100% | 100/125/150/200% | UI scaling |
| `camera.verticalFov` | Float | 60° | 20–100° | Viewport vertical FOV |

### 9.2 Default Presets

- **Real Sky**: full 109,400-star HYG v42 catalog, read-only enabled, rotation X 290°, Y 0°, Z 23.33°, angular sigma 1.0 arcmin, Soft HDR, ACES, sRGB, all other rendering defaults.
- **New Procedural Sky**: all generation defaults in Section 9.1, read-only disabled, rotation 0/0/0, algorithm version 1. The user explicitly generates before the new snapshot replaces the active real sky.
- **Legacy Pixel Compatibility**: legacy pixel sigma 0.5 and existing catalog rotation/content; all other render defaults remain selectable. Legacy catalog import does not require this mode, but it is available for matching Cinematic Shaders presentation.

---

## 10. Compatibility & Distribution

### 10.1 Hard Dependencies

| Dependency | Version | Purpose |
|---|---|---|
| C++ standard library | C++20 | Core and public API |
| MSVC | C++20-capable; initial verified toolchain | Supported native compilation |
| CMake | 3.28+ | Configure/build/package |
| Windows | 10/11 x64 | D3D11 renderer and generator |
| Windows SDK | 10.0.22621+ | D3D11, WIC, Win32, shader tools |
| D3D11 feature level | 11.0 | Renderer runtime |
| Shader Model | 5.0 | HLSL blobs |
| Dear ImGui | `v1.93.1` | Generator UI only |
| nlohmann/json | `v3.12.0` | Infrastructure JSON only |
| Python | 3.11+ | Conversion and validation CLIs |

Core has no third-party dependency. The external minimal consumer does not depend on Dear ImGui, WIC, Python, or nlohmann/json.

### 10.2 Soft Dependencies

| Dependency | Fallback Behavior |
|---|---|
| Hardware GPU | WARP may run correctness tests; performance reporting requires hardware |
| RenderDoc | Optional external capture/debugging; all normal rendering and profiling work without it |
| Doxygen-compatible tooling | Public headers remain readable; generated API site is deferred |
| GitHub CLI | Repository/release convenience only; not a build/runtime dependency |

### 10.3 Known Conflicts

- **Render-state conflicts**: integrations often share D3D11 state. Every touched render target, viewport, shader, buffer, sampler, blend/raster/depth state, and input-assembler state is captured and restored on every exit path.
- **Color-pipeline conflicts**: applying ACES/sRGB in both TheStars and the consumer double-transforms output. Consumers using an existing tonemapper select Off/Linear.
- **Threading conflicts**: renderer methods and D3D11 immediate-context calls are owner-thread only. Deferred contexts are unsupported.
- **Device lifetime conflicts**: the caller owns device/context lifetime and must keep them valid until renderer destruction. Device removal requires recreation.
- **Legacy recipe loss**: `STRC` v6 omits generation fields. Save the JSON recipe when reproducibility is required.
- **Data licensing**: HYG-derived catalogs carry CC BY-SA 4.0 obligations. MIT code licensing does not replace data attribution/share-alike notices.

### 10.4 Environment Guidance

Use a clean CMake build with the documented presets. `fxc` and SDK tools are discovered through the active toolchain/environment rather than a hardcoded SDK-version list. The generator can run from any writable extracted folder. No KSP, Unity, Cinematic Shaders, plugin load order, or game installation is required.

Consumers include public headers, link the desired CMake targets, supply valid D3D11 objects, and follow the integration/coordinate/render-state documentation. HLSL and binary fixtures can be adapted independently with their licenses and contracts retained.

### 10.5 Update Path

Releases use Semantic Versioning 2.0 and tags `vX.Y.Z`. Pre-1.0 releases may refine the API; 1.0 establishes public compatibility guarantees. Settings, session, and recipe files have independent integer schema versions. Readers support documented older versions, apply migrations, and reject unknown newer versions without overwriting them. Generation algorithm versions remain stable for reproducibility. `CHANGELOG.md` records features, fixes, breaking changes, migrations, and data/catalog changes.

---

## 11. Testing & Acceptance Criteria

| ID | Criterion | Verification Method |
|---|---|---|
| AC1 | Clean checkout configures, builds, compiles all shaders, and runs tests with documented commands | CI/local clean-build run |
| AC2 | Core contains no Windows, D3D11, ImGui, JSON-library, KSP, or Unity dependency | Target dependency and include audit |
| AC3 | `STRC` v4/v5/v6 golden files decode correctly; v6 output round-trips all representable fields | Golden binary and round-trip tests |
| AC4 | Truncated, oversized, invalid-version, non-finite, malformed UTF-8, and invalid-direction inputs fail without partial publication | Negative file/API tests |
| AC5 | Synthetic HYG CSV conversion produces exact expected records and accepted/rejected diagnostics | Python golden fixture tests |
| AC6 | Strict/non-strict CSV behavior, Sol filtering, distance filtering, Y flip, magnitude sorting, and hero flags match the contract | Python unit tests |
| AC7 | Repeated generation from the same complete recipe/version produces identical canonical records | Golden vectors across clean processes |
| AC8 | Different seeds/recipes produce expected controlled changes; stale worker results never publish | Generation and concurrency tests |
| AC9 | External sample renders HYG `RealSky.bin` and both expanded 250k/400k Tycho-2 catalogs using caller device/context/camera/target without generator dependencies | End-to-end sample execution and per-catalog readback |
| AC10 | Every touched D3D11 state is restored after success and injected early failures | D3D11 state snapshot tests |
| AC11 | Overlapping stars retain both contributions through additive blending | Render-target readback comparison |
| AC12 | Angular sizing responds correctly to FOV/resolution; legacy pixel mode preserves pixel sizing | Parameterized render tests |
| AC13 | Coordinate rotation and known bright-star positions match reference projections | Known-vector and image tests |
| AC14 | Six cubemap faces have correct orientation, 90° FOV, dimensions, suffixes, and continuous shared edges | Face readback and seam tests |
| AC15 | Classic and Soft HDR bloom, Off/ACES, Linear/sRGB, extinction, and dimming options follow their contracts | Shader/render golden tests |
| AC16 | Generator restores a valid session and falls back correctly for missing/invalid session/catalog data | Startup integration tests |
| AC17 | Catalog save/load/new/save-as/delete, read-only confirmation, recipes, and atomic writes behave correctly | Filesystem integration tests |
| AC18 | Generator exports six valid PNGs and an optional complete recipe; failure preserves prior files | WIC decode and failure-injection tests |
| AC19 | RMB look, wheel FOV, Esc, Home, F1, Ctrl+O/Ctrl+S, and ImGui capture rules work | Interactive acceptance script |
| AC20 | Window/panel sizes, palette, typography, focus, DPI scaling, notifications, and error persistence match Section 6 | Screenshot and interactive UI audit |
| AC21 | CPU/frame/GPU/per-pass statistics are populated and export progress identifies each face | Runtime profiling check |
| AC22 | 1080p/4K and 50k/100k/500k benchmark results plus the expanded 400k Tycho-2 catalog are recorded with reference hardware | Reproducible benchmark report |
| AC23 | Device removal returns a distinct error and caller-directed recreation restores rendering | D3D11 device-removal test |
| AC24 | Partial initialization and teardown release every resource; steady-state render performs no heap allocation | Debug allocation hooks, leak checks, failure injection |
| AC25 | Generator has no starfield enable/disable toggle and always renders the active catalog | UI inventory and runtime check |
| AC26 | Package contains required executable/data/docs/notices and works from a clean extracted directory | Clean-machine/package smoke test |
| AC27 | HYG/CC BY-SA, MIT, and third-party notices are present in source and binary distributions | Packaging/license audit |
| AC28 | Every approved string ID in Section 7 is defined exactly once and referenced or explicitly marked reserved for CLI/future error paths | String inventory test |

---

## 12. Open Questions / Assumptions

No open design questions remain.

Assumptions:

- The repository remains private until the user chooses a public release; package and documentation design supports public distribution.
- Original code is MIT-licensed, while HYG-derived catalogs retain CC BY-SA 4.0 obligations.
- Dependency versions are pinned during bootstrap and recorded in the dependency manifest; no unversioned network fetch is required for a reproducible build.
- Segoe UI is available on supported Windows versions and is not redistributed.
- Reference hardware and driver versions are recorded when benchmarks are run; performance claims use those measured environments.
- Legacy catalog import is the compatibility path for existing procedural skies; exact regeneration of their original seeds is not promised.
- The v3 FlyByWire reference tree is available for subsequent bootstrap and implementation workflows.

---

## 13. Revision History

| Date | Author | Change |
|---|---|---|
| 2026-12-24 | User and Kimi Code | Initial implementation-ready specification after FlyByWire Phases 0–7 |
| 2026-12-24 | Kimi Code | Pin Dear ImGui `v1.93.1` and nlohmann/json `v3.12.0` during bootstrap planning |
| 2026-12-24 | User and Kimi Code | Add expanded HYG + Tycho-2 data and require 250k/400k render coverage plus 400k benchmarks |
