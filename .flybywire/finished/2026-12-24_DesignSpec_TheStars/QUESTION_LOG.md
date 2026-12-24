# Question Log — TheStars

## Original Design Ask

> This is a brand new project, we'll be using FlyByWire for this first workflow - "C:\Users\Matt\source\repos\FlyByWire\versions\v3"  <---start with the router.  I have another project called Cinematic Shaders that was written for Kerbal Space Program, here "C:\Users\Matt\source\repos\CinematicShaders" - what I would like to do is turn the procedural starfield portion into a general C++ and HLSL library that others can use.  This is potentially a large project with many steps, and it will likely make sense during the work to delegate the work to sub-agents on the secondary profile at times.  There are a few things to consider in terms of providing all of it as a general library - first, the scripts that convert the sky from the hipparcos CSV files into the .bin files used by Cinematic Shaders.  Second, anyting that is KSP-specific needs to be re-evaluated, however *most* of that is related to byproducts of replacing the sky(cubemaps etc) not necessarily to the sky itself.  Third, the "generator" - because KSP provides a visualizer(the game itself), a UI, etc, we were able to build that into the game.  I think we should include a generator as a standalone "viewport" (look around with mouse while holding right click, UI with settings - we can use DearImGui for that and just duplicate the KSP settings UI) - it would be a simple DirectX rendering viewport with just our fullscreen star rendering so people could preview the sky and use the save/load etc.  It also gives us a way to test and validate our work, set up indepth performance profiling, offer cubemap-face exports etc.   The primary "sell" of this will be that it's the real sky, real stars, with customizable parameters to show it off how you want, with the generator "preview" being for people who want to save the stars out as a cubemap, create their own procedural sky, or just determine what rendering parameters make sense for the real stars in their game.  Currently this project is not a git repo, so the first steps should involve initializing the repo and setting up the remote and establishing a commit procedure.  We should use https://www.conventionalcommits.org/en/v1.0.0/ to guide our commit messages and should make note of that in the agents.md file(which should be created here as well).

## Phase 0

No user questions were asked. Local research was performed first as required.

## Phase 1

The following questions were presented on 2026-12-24. Answers are recorded below.

1. **Identity**: Confirm `TheStars`; target C++ game/engine developers and technical artists; pitch: “The real sky and deterministic procedural starfields, rendered with customizable C++/HLSL building blocks.”
2. **Core intent**: Confirm that users should be able to load the real sky, tune its appearance, generate a deterministic custom sky, preview it interactively, and export reusable assets.
3. **Success criteria**: Propose an end-to-end release check: convert HYG CSV → load catalog → preview real stars → generate a procedural catalog → save/reload it → export six cubemap faces → inspect CPU/GPU timings.
4. **Scope boundaries**: Propose portable catalog/generation core, conversion/validation tools, D3D11/HLSL renderer, and standalone generator. Exclude KSP integration, Kartographer/STAR console, gameplay overlays, and additional graphics backends from the initial release.
5. **MVP vs deferred**: Propose that the MVP include the complete end-to-end path above, with star naming, constellation metadata, packed cubemap export, and alternative backends deferred.
6. **Platform constraints**: Propose Windows 10/11 x64 for the generator, C++20/MSVC/CMake, D3D11 Shader Model 5.0, and Python 3.11+ tools; keep the catalog/generation core platform-independent.
7. **Compatibility**: Propose legacy `STRC` v4-v6 read support and v6 export, with no runtime dependency on KSP, Unity, or Cinematic Shaders.
8. **Persistence/lifecycle**: Propose explicit catalog save/load plus versioned JSON generator settings and last-session restoration, with forward-compatible defaults for missing settings.

### Answer — Primary Intent and Scope

> I want to clarify the experienca end scope here - the intent of the generator and preview is correct, but the overall project's intent is to provide a real-time starfield rendering library to be used in other game or realtime rendering projects.  IE if someone wanted to add Cinematic Shaders starfield to their game, this is what they would use.

Recorded interpretation:

- The embeddable real-time starfield rendering library is the primary product.
- The generator is a reference integration, authoring environment, and validation/profiling tool built on the library's public API.
- The end-to-end success criteria must include an external renderer consumer supplying its own device/context, catalog, camera, settings, and render target.
- Library integration documentation and a minimal consumer example are in scope.
### Answer — Adaptation and Remaining Recommendations

> That sounds mostly correct but I want to clarify - I'd like it to also be a useful resource for a project like https://github.com/northaxosky/fallout4-community-shaders <---if they wanted to change the normal star dome for example.  I'm NOT saying I want any creation engine or fallout 4 rendering info etc in the project, simply that I want to make sure the project and library make available the useful parts such that a project like that could adapt them relatively "easily".  Beyond this clarification, accept the remaining recommendations

Recorded interpretation:

- Modular catalog types, generation algorithms, coordinate/color utilities, HLSL, and documented rendering contracts are independently reusable deliverables.
- Another rendering project can adapt the useful components through its own integration layer without using the generator or introducing game-specific code into TheStars.
- No Creation Engine or Fallout 4 integration is in scope.
- The external-consumer acceptance scenario includes both direct library use and selective adaptation of shaders/data/generation code.

All remaining Phase 1 recommendations were accepted:

1. **Identity**: TheStars; C++ game/engine developers, rendering-framework authors, and technical artists.
2. **Core intent**: Embeddable real-time real-sky/procedural rendering; generator as reference consumer and authoring/validation tool.
3. **Success criteria**: External rendering integration plus HYG conversion, loading, preview, deterministic generation, save/reload, six-face export, and CPU/GPU timings.
4. **Scope**: Portable core, tools, D3D11/HLSL renderer, generator, integration docs, and minimal external-consumer example. No KSP, gameplay overlays, or extra backends in the initial release.
5. **MVP**: Complete end-to-end library and generator path. Names, constellations, packed cubemaps, and other backends are deferred.
6. **Platform**: Windows 10/11 x64 generator; platform-independent core; C++20/MSVC/CMake; D3D11 SM 5.0; Python 3.11+.
7. **Compatibility**: Read `STRC` v4-v6 and export v6; no KSP/Unity/Cinematic Shaders runtime dependency.
8. **Persistence**: Explicit catalog save/load, versioned JSON settings, and previous-session restoration with documented defaults.

**Phase 1 complete.**

## Phase 2

The following technical architecture questions were presented on 2026-12-24. The user answered **“accept all”**; every recommendation in Q9-Q16 is approved.

9. **Implementation layers**: Propose a dependency-free C++20 catalog/generation core; application services for conversion, generation jobs, persistence, and export orchestration; D3D11/HLSL, Win32, and Dear ImGui infrastructure. The generator consumes only public interfaces.
10. **UI layer**: Confirm Win32 + D3D11 + Dear ImGui, with viewport rendering separated from widgets so the renderer remains embeddable.
11. **Data/schema**: Propose canonical C++ catalog/settings types, explicit checked `STRC` v4-v6 decoding, v6 catalog export, and a separate versioned JSON generation recipe containing every procedural parameter.
12. **Dependencies**: Propose standard-library-only core and Python-standard-library conversion tools; D3D11/Windows SDK for the renderer; Dear ImGui for the generator only. Prefer system WIC for PNG and evaluate DirectXTex only if DDS is selected.
13. **Data sources**: Propose explicit CSV input paths, support for HYG v42's documented schema, reproducible conversion reports, and optional ready-to-use attributed HYG catalogs in release packages.
14. **Update cadence/threading**: Propose per-frame rendering, immediate render-setting updates, and on-demand procedural generation on a worker with latest-request-wins cancellation. Catalog publication and D3D11 calls remain on the render owner thread.
15. **Performance**: Propose a 50,000-star default, UI range up to 100,000, API validation up to 500,000, and benchmark scenarios at 1080p/4K with per-pass GPU and generation timings. Hardware-independent FPS guarantees are not proposed.
16. **Persistence**: Propose atomic JSON writes, per-user settings under `%APPDATA%/TheStars`, user-selected catalog/export paths, and previous-session restoration without registry dependence.

## Phase 3

The following mechanics and behavior questions were presented on 2026-12-24. The user answered **“accept all”**; every recommendation in Q17-Q23 is approved.

17. **Activation/lifecycle**: Propose explicit library initialization with caller-owned D3D11 objects, explicit render/export calls, and no hidden device acquisition. The generator restores a valid previous session or opens the bundled real-sky catalog; load/generate/save/export are explicit actions.
18. **States**: Propose independent catalog (`Empty`, `Loading`, `Ready`, `Error`), generation (`Idle`, `Pending`, `Running`), and export (`Idle`, `Running`, `Complete`, `Error`) states. The previous valid catalog remains visible during generation/export and after failures.
19. **Entities**: Propose `Catalog`, `StarRecord`, `CatalogMetadata`, `GenerationSettings`, `RenderSettings`, `Camera`, `RenderTarget`, `RenderStatistics`, and `ExportRequest`. Generalize Hipparcos ID to a stable source-record ID and preserve legacy ID/hero mappings.
20. **Algorithms/fidelity**: Preserve documented apparent-magnitude flux, Ballesteros temperature, blackbody color, PCG/Marsaglia generation, galactic density, Gaussian PSF, bloom modes, and optional ACES. Offer angular-arcminute PSF as the default plus legacy screen-pixel compatibility. Replace racy compute accumulation with additive-blended star primitives while retaining the flux/PSF contract. Make tonemapping/gamma and caller-supplied extinction/dimming explicit options.
21. **Edge cases**: Reject malformed catalogs and invalid settings without replacing the active catalog; report CSV row errors with line numbers; allow an empty valid catalog; validate finite/unit directions and bounds; use documented star-size clamps.
22. **Failures**: Propose explicit error codes/messages through result types, optional logging callbacks, atomic file replacement, and device-removal errors that require caller-directed renderer recreation. Expected I/O and validation failures do not throw across the public API.
23. **Randomness/determinism**: Propose reproducibility by complete recipe + algorithm version, fixed PCG behavior, golden vectors, and deterministic result publication. Use integer hashing for new recipes; existing skies remain available through catalog import rather than claiming bit-exact legacy procedural regeneration.

## Phase 4

Local visual references reviewed: `CinematicShaders/screenshots/KerbinStarfieldUISS.png`, `KerbinStarfieldGeneratedSciFi.png`, and `UI/CinematicShadersUIStrings.cs:103-232`.

The following UX questions were presented on 2026-12-24. The user answered **“accept all”**; every recommendation in Q24-Q31 is approved.

24. **Access/input**: Launch `TheStarsGenerator.exe`; RMB-drag over the viewport controls yaw/pitch, wheel adjusts 20-100° vertical FOV, Esc releases capture, Home resets view, F1 toggles UI, Ctrl+O loads, and Ctrl+S saves. No translation or gamepad input in the MVP.
25. **Layout**: Default 1600x900, minimum 1024x640; 28px menu, 24px status bar, full remaining viewport, and resizable 380px right panel (320-520px). Right-panel tabs: `Starfield`, `Export`, `Performance`. Starfield preserves catalog/rendering/main/advanced section order. Use native file dialogs and explicit destructive confirmations.
26. **Visual reference/mood**: Preserve the source UI's compact grouping and yellow-green section accents, presented as a restrained dark desktop tool with an unobstructed black sky.
27. **Visual specs**: Viewport `#000000`; panel `#161A1F`; widgets `#252B33`; hover `#35404C`; active `#4A6472`; text `#E6EAF0`; muted `#9AA4B2`; accent `#9ACD32`; warning `#FFB454`; error `#FF6B6B`; success `#67C587`; border `#303944`. Segoe UI 16px, 28px controls, 8px spacing, 4px rounding, 1px borders, opaque panels, and no decorative glow. No custom icon font in the MVP.
28. **Animation/timing**: Immediate camera response without smoothing; continuous vsynced preview; 80ms hover transitions; 100ms modal fades; animated progress indicator for active jobs; success toasts for five seconds; errors remain until dismissed.
29. **Feedback**: Status bar shows catalog/count plus current generation/frame/GPU timings; save/export toasts; modal actionable errors; disabled-control explanations; per-face export progress. No audio or haptics.
30. **Accessibility**: Per-monitor DPI awareness, 100/125/150/200% UI scaling, keyboard navigation, visible focus, text/icon-independent state labels, and no required motion. Screen-reader support and a separate high-contrast theme are deferred.
31. **Localization**: English MVP with centralized strings, UTF-8 paths/catalog names, and wrapping labels. Translation catalogs and RTL layout are deferred.

## Phase 5

The following content, asset, and string questions were presented on 2026-12-24. The user accepted all recommendations except Q35's proposed `Render Starfield` toggle: the generator always renders the active sky, so no enable/disable option will be present. The user's response: **“35 - we can probably eschew the use of the \"enable procedural starfield\" option as not rendering it isn't useful standalone.  Otherwise, accept all”**.

32. **Asset inventory**: Propose a full attributed HYG v42 `RealSky.bin` default catalog; HLSL source and compiled shader blobs; default JSON settings/schema; original synthetic CSV/catalog test fixtures; MIT/CC-BY-SA/third-party notices; and generator-created documentation screenshots. No sky textures, models, audio, custom cursors, or custom icon font.
33. **Asset sources/naming**: Reuse MIT Cinematic Shaders code where appropriate, HYG data under CC BY-SA 4.0 with Astronexus/ESA/Hipparcos attribution, pinned Dear ImGui, system Segoe UI, and original test assets. Use `assets/catalogs/RealSky.bin`, `shaders/*.hlsl`, `assets/config/*.json`, and lower-snake-case tool/data names where practical.
34. **Placeholder policy**: No placeholder or synthetic data may be presented as the real sky. Synthetic catalogs are test-only and clearly labeled. Missing default data produces an actionable error and procedural generation remains available. Release UI strings and shaders must be final functional assets.
35. **String table**: Reuse the source starfield labels/tooltips with general-library naming corrections (`Catalog Rotation`, `Hero Star Count`). Add explicit File/View/Export/Help, export, performance, job, confirmation, about, and error strings; Section 7 of the final specification enumerates every label and message. The proposed `Render Starfield` toggle was removed by the user's answer.
36. **Voice/tone**: Concise, neutral, technical sentence case with real units and actionable errors. Use `real-sky`, `procedural`, and `apparent visual magnitude` consistently; exclude Kerbal/lore language and subjective labels such as `Wild West`.

## Phase 6

The following configuration, compatibility, and distribution questions were presented on 2026-12-24. The user answered **“accept all”**; every recommendation in Q37-Q42 and the native/UI/data module confirmations are approved.

37. **Settings**: Preserve source defaults/ranges for exposure, bloom, generation, rotation, and galactic controls; use direct red-giant frequency semantics. Default to angular sigma 1.0 arcminute (UI 1-2), legacy pixel sigma 0.5 (UI 0.5-4), Soft HDR, ACES, and sRGB. Default catalog count 50,000 and seed 12,345. Export PNG faces at 1024px by default with 256/512/1024/2048/4096 options, 90° FOV, and `PX/NX/PY/NY/PZ/NZ` suffixes. GPU timings, vsync, and 100% UI scale default on. Standalone extinction/dimming controls are manual preview multipliers defaulting to Off. Full defaults and ranges will appear in Section 9.
38. **Persistence**: `%APPDATA%/TheStars/settings.json` stores application/export/accessibility settings; `session.json` stores camera, active catalog, and render/generation state. Both are versioned and atomic. Optional `<Catalog>.recipe.json` stores complete reproducibility data. Save session on clean exit and explicit save actions.
39. **Distribution**: CMake source targets `TheStars::Core` and `TheStars::D3D11`, public headers, HLSL source, static-library packages, conversion CLI, and `TheStarsGenerator-<version>-win-x64.zip` with executable, default catalog, and notices. Initial public integration API is C++20; a stable C ABI is deferred.
40. **Compatibility**: Windows 10/11 x64, D3D11 feature level 11.0, Shader Model 5.0, MSVC with C++20, CMake 3.28+, Windows SDK 10.0.22621+, and Python 3.11+. Immediate context only; renderer saves/restores all touched D3D11 state. WARP may be used for correctness tests, not performance claims.
41. **Versioning**: Semantic Versioning 2.0 with `vX.Y.Z` tags, independent integer settings/schema/algorithm versions, documented migrations, and curated `CHANGELOG.md`. Pre-1.0 releases may evolve the API; 1.0 establishes compatibility guarantees.
42. **Documentation**: README quickstart, integration guide, rendering/threading/state contract, catalog format, generation recipes, coordinate conventions, generator manual, export guide, performance guide, licensing/attribution, API reference comments, and a minimal external-consumer example.

Native/UI/data module confirmations included: immutable catalog snapshots; renderer calls confined to its owner thread; ImGui capture flags gate viewport input; explicit little-endian I/O and static layout checks; no framework-specific code in reusable modules.

## Phase 7

The restored v3 `reference/02-architecture-patterns.md` was loaded and used. The following architecture justification questions were presented on 2026-12-24. The user answered **“accept all”**; every recommendation in Q43-Q47 is approved.

43. **Patterns**: Propose explicit State Machines for catalog/generation/export modes; Repository interfaces for catalogs/settings/recipes; a fixed Pipeline for conversion, rendering, and export stages; MVP for the generator; a fallible factory method for multi-stage D3D11 renderer construction; immutable catalog snapshots; and composition-root dependency injection.
44. **Layering**: Core owns records, settings values, math, validation, and procedural generation. Application owns use cases, job coordination, presenter, and storage/renderer/encoder abstractions. Infrastructure owns `STRC`/JSON stores, WIC, D3D11 renderer/profiler, Win32, and ImGui. Python tools and the minimal consumer remain separate consumers of documented contracts.
45. **Dependencies**: Core has no external dependencies. Application depends on Core. Infrastructure depends on Core and only the Application abstractions it implements. The D3D11 renderer depends directly on Core for simple external integration. Generator composition wires concrete infrastructure to application services. Cross-language compatibility is verified through format documentation, static assertions, and golden fixtures.
46. **Anti-pattern controls**: Split the source monolith by responsibility; eliminate global mutable state; confine D3D11/Win32/ImGui types; use setting descriptors/named constants; use direct sequential calls rather than implicit event flow; profile before optimizing; verify duplicated layouts with tests rather than introducing premature code generation.
47. **Next workflow**: After design approval, return to `ProjectBootstrap.md`, produce the planning worksheet/implementation plan/skeleton/frozen gates, and stop before feature implementation as that workflow requires.
