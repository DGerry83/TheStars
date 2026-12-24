# Research Notes — TheStars Design Specification

## Scope and Sources

Research covers the starfield implementation in `C:\Users\Matt\source\repos\CinematicShaders`, its HYG conversion tools, settings UI, native renderer, and cubemap support. The source project was treated as read-only.

The new repository was initialized on `main`, with private remote `https://github.com/DGerry83/TheStars`. `AGENTS.md`, `.gitignore`, the environment cache, and this session's artifacts are the only project files created so far.

## Available APIs / Capabilities

### Real-sky catalog conversion

The source calls the feature “Hipparcos,” but the converter consumes **HYG v42**, which combines Hipparcos identifiers with other catalog entries:

- Input: `HipparcosData/hyg_v42csv/hyg_v42.csv`.
- Converter: `HipparcosData/Tools/convert_hyg.py`.
- Required source fields: `hip`, `x`, `y`, `z`, `mag`, `ci`, `dist`, `proper`, and `spect`.
- Sol, missing/zero positions, and distances at or above 100,000 pc are filtered out.
- Positions are normalized, then Y is negated to correct the source sky orientation.
- B-V color index is converted to temperature with Ballesteros' formula; temperature is converted to RGB with the Tanner Helland approximation.
- Stars are sorted brightest-first by apparent visual magnitude. Named stars receive the hero flag.
- Outputs include the full catalog and brightest 80k/50k/20k subsets. The script also creates a Polaris-specific debug catalog, which is development tooling rather than a general-library default.

The checked-in `hyg_v42.bin` passes the source validator:

| Property | Value |
|---|---:|
| Format | `STRC` version 6 |
| Stars | 109,400 |
| Hero/named stars | 492 |
| File size | 5,251,456 bytes |
| Catalog rotation | X 290°, Y 0°, Z 23.33° |

### Binary catalog format

The C# reader/writer and Python converter agree on a little-endian format:

- 256-byte header containing magic, version, flags, counts, seed, eight generation values, Euler rotation, display name, timestamp, and reserved bytes.
- 48-byte records containing a 32-bit catalog ID, distance in parsecs, spectral enum, flags, direction XYZ, magnitude, RGB, and temperature.
- Header flags include read-only, custom-name, and procedural-catalog bits.
- Version 6 records only eight generation parameters. The renderer has additional generation settings that are not fully represented in this header.

Relevant sources: `Core/StarCatalogManager.cs`, `NativePlugin/include/StarfieldNative.h`, and `HipparcosData/Tools/convert_hyg.py`.

### Procedural generation

`NativePlugin/src/StarfieldNative.cpp:2991` generates the catalog on the CPU:

- A PCG-style seeded random sequence and Marsaglia sampling produce deterministic directions on a sphere.
- Separate hero and regular-star passes produce different magnitude ranges and flags.
- Rejection sampling applies galactic disc, band, bulge, noise, and clustering controls.
- Magnitude, spectral class, luminosity class, temperature, blackbody color, saturation, and estimated distance are derived per star.
- Hero and regular partitions are each sorted by magnitude.
- The result is retained on the CPU for saving and staged into a D3D11 structured buffer.

The current function unnecessarily requires a D3D11 device before generation. The mathematical generator can be extracted into portable C++ with no graphics dependency.

### Rendering pipeline

The existing D3D11 path is directly reusable as a behavioral reference:

1. A Shader Model 5.0 compute shader reads the structured catalog, rotates and projects each direction, culls off-screen stars, and splats a Gaussian point-spread function into an `R11G11B10_FLOAT` HDR target (`StarfieldPass1.hlsl`).
2. A fullscreen triangle composites the HDR target.
3. Classic bloom performs thresholded separable blur taps in the composite shader (`StarfieldPass2.hlsl`).
4. Soft bloom adds prefilter/downsample, horizontal and vertical blur, upscale, and final composite passes.
5. Both composite paths apply ACES-style tonemapping and gamma encoding.
6. Six fixed camera bases render +X, -X, +Y, -Y, +Z, and -Z cubemap faces (`StarfieldNative.cpp:3895`).
7. D3D11 timestamp queries already provide an example for GPU profiling.

### Settings suitable for the Dear ImGui generator

`UI/Tabs/StarfieldTab.cs` supplies the control inventory, defaults, ranges, grouping, and update behavior:

- Catalog selection, new/save/save-as/delete, read-only state, and active catalog metadata.
- Rendering: exposure, star softness, bloom threshold/intensity/mode, color saturation, extinction, dimming, and catalog rotation.
- Main generation: seed, catalog size, min/max magnitude, hero count, main-sequence strength, and red-giant frequency.
- Advanced generation: magnitude bias, population bias, clustering, disc flatness/falloff, band boost/sharpness, and bulge shape/noise.
- Rendering controls update immediately; expensive generation controls invalidate the catalog and are throttled/debounced.

Kartographer, STAR console, navball, vessel tracking, game audio, and skybox-restoration controls belong to KSP features and are not required for the core starfield library.

## UI / Rendering / I/O Options and Constraints

- **Generator**: Win32 + D3D11 + Dear ImGui is the shortest path because it can consume the extracted renderer directly. The viewport needs right-drag look, adjustable field of view, resize handling, and an unobstructed preview mode.
- **Library rendering API**: Accept an explicit camera basis, vertical FOV, output dimensions, catalog, and immutable render settings. The caller should control the render target and compositing environment.
- **Core generation API**: Accept generation settings and return an owned catalog without requiring D3D11. This enables command-line generation, tests, and non-Windows reuse.
- **Catalog I/O**: Use explicit little-endian decoding/encoding and checked sizes instead of dumping native structs. Validate counts, truncation, non-finite values, direction lengths, and supported versions.
- **Exports**: The renderer can already produce six faces, but file encoding is a separate infrastructure concern. PNG, DDS, and EXR/HDR support require an explicit MVP choice.
- **Persistence**: KSP `ConfigNode` must be replaced. A documented, versioned settings format should round-trip every generator and renderer value needed to reproduce a preview.
- **Profiling**: CPU generation timing, per-pass GPU timestamps, catalog counts, output size, and frame time fit the standalone tool. RenderDoc-compatible markers/capture workflows can be added without making RenderDoc a runtime dependency.

## Existing Precedents

- The source code is MIT-licensed according to `CinematicShaders/README.md` and its license file.
- HYG v42 and derived real-sky `.bin` files are identified as **CC BY-SA 4.0**, copyright Astronexus. Generated catalogs without HYG data are described as original works.
- The project credits ESA/Hipparcos and Tiffany352's Godot Starlight project for inspiration and the PSF implementation.
- `HipparcosData/Tools/README.md` identifies `convert_hyg.py`, `generate_catalog_jsons.py`, and `validate_catalog.py` as the essential catalog tools. The JSON generator has additional IAU-name provenance requirements and is separable from basic rendering.
- Existing catalog rotation and Y-flip behavior must be captured by coordinate-convention tests before refactoring.

## Compatibility Concerns and Findings

### KSP/Unity coupling to remove from the core

- Unity rendering callbacks and `IUnityInterfaces` types.
- KSP root paths, `ConfigNode`, scenario modules, game scenes, logging, and toolbar/UI types.
- Galaxy camera replacement, stock cubemap restoration, and scene skybox state.
- Atmospheric scattering, sun glare, planetary dimming, and game camera calculations supplied by KSP systems.
- Kartographer, STAR console, labels, navball assets, audio, and savegame integration.

A general renderer may accept caller-supplied extinction/dimming values, but those effects should not determine the portable catalog model.

### Behavior requiring an explicit contract

1. **Star softness conflict**: settings and native headers describe `BlurPixels` as angular sigma in radians, and the UI displays arcminutes. The current HLSL instead treats it directly as screen-space pixels (`StarfieldPass1.hlsl:390`). The extraction must choose and test one meaning; preserving current visual behavior implies pixel-space sigma with corrected naming/UI.
2. **Magnitude semantics**: HLSL calls the record field absolute magnitude, but HYG conversion writes apparent `mag`, and procedural generation derives distance from it as apparent magnitude. The portable record should name this apparent visual magnitude.
3. **Scatter accumulation**: `RWTexture2D` read-modify-write additions from multiple threads are unordered and can lose overlapping star contributions. A general library needs a correctness decision and regression test rather than carrying forward the comment that races are acceptable.
4. **Format completeness**: `STRC` v6 omits several generation controls, so a saved procedural catalog does not contain every input needed to regenerate it. Either define a new version or store complete settings separately while retaining v6 compatibility.
5. **State ownership**: the source renderer uses process-global mutable state and mixes catalog, rendering, text, game overlays, and export responsibilities. The library needs instance-owned renderer state and narrower components.
6. **Coordinate conventions**: HYG Y negation, runtime XYZ Euler rotation, camera basis handedness, image V direction, and cubemap face orientations must be specified together to prevent mirrored skies and seams.
7. **Atmospheric extinction**: current pixel shaders approximate extinction using distance from screen center and do not use the supplied `AtmosphereUp` vector for that calculation. This is not a general astronomical model and should remain optional/caller-controlled.
8. **Color saturation**: saturation is baked into generated star colors, making it a regeneration control rather than a cheap render-only control. Preserve that behavior initially or explicitly redesign it.
9. **Shader cleanup**: Pass 1 retains unused procedural/noise functions even though catalog generation occurs on the CPU. Extraction should separate retained rendering code from obsolete shader-generation remnants.
10. **Converter defaults**: fixed input paths, multiple automatic subsets, timestamps, and the Polaris debug output should become explicit, reproducible CLI options.

### Local toolchain

- Git 2.51.2 and authenticated GitHub CLI are available.
- Python 3.14.0 is available for conversion and validation tools.
- MSVC 14.44, Windows SDK 10.0.26100.0, `fxc`, and `dxc` are available.
- CMake 4.3.1 is bundled with Visual Studio 18 but is not on `PATH`.
- No dependency or package-manager choice has been made for Dear ImGui or image export.

## Gaps Requiring User Decisions

- MVP feature boundary and whether the first milestone prioritizes catalog/tools, the library, or the interactive generator.
- Fidelity requirement: exact legacy visual compatibility versus an opportunity to correct accumulation and softness behavior immediately.
- Public API requirements, including a stable C ABI for non-C++ consumers.
- Initial platform/compiler support beyond Windows, MSVC, D3D11, and Shader Model 5.0.
- Accepted dependencies and dependency-distribution policy for Dear ImGui and image formats.
- Export formats, maximum cubemap size, HDR retention, and screenshot/export naming.
- Settings schema, default paths, autosave behavior, and whether UI layout persists.
- Performance budgets and target hardware.
- Whether names, constellations, JSON sidecars, and star selection are deferred KSP-independent extensions or MVP features.
- Public release visibility and final license/attribution packaging.

## Phase 0 Result

Local research is complete. The request has enough technical grounding for intent/scope clarification, but it does not yet have the approved design specification required by `ProjectBootstrap.md`.
