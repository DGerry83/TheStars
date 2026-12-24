# Question Log — TheStars

## Original Design Ask

> This is a brand new project, we'll be using FlyByWire for this first workflow - "C:\Users\Matt\source\repos\FlyByWire\versions\v3"  <---start with the router.  I have another project called Cinematic Shaders that was written for Kerbal Space Program, here "C:\Users\Matt\source\repos\CinematicShaders" - what I would like to do is turn the procedural starfield portion into a general C++ and HLSL library that others can use.  This is potentially a large project with many steps, and it will likely make sense during the work to delegate the work to sub-agents on the secondary profile at times.  There are a few things to consider in terms of providing all of it as a general library - first, the scripts that convert the sky from the hipparcos CSV files into the .bin files used by Cinematic Shaders.  Second, anyting that is KSP-specific needs to be re-evaluated, however *most* of that is related to byproducts of replacing the sky(cubemaps etc) not necessarily to the sky itself.  Third, the "generator" - because KSP provides a visualizer(the game itself), a UI, etc, we were able to build that into the game.  I think we should include a generator as a standalone "viewport" (look around with mouse while holding right click, UI with settings - we can use DearImGui for that and just duplicate the KSP settings UI) - it would be a simple DirectX rendering viewport with just our fullscreen star rendering so people could preview the sky and use the save/load etc.  It also gives us a way to test and validate our work, set up indepth performance profiling, offer cubemap-face exports etc.   The primary "sell" of this will be that it's the real sky, real stars, with customizable parameters to show it off how you want, with the generator "preview" being for people who want to save the stars out as a cubemap, create their own procedural sky, or just determine what rendering parameters make sense for the real stars in their game.  Currently this project is not a git repo, so the first steps should involve initializing the repo and setting up the remote and establishing a commit procedure.  We should use https://www.conventionalcommits.org/en/v1.0.0/ to guide our commit messages and should make note of that in the agents.md file(which should be created here as well).

## Phase 0

No user questions were asked. Local research was performed first as required.

## Phase 1

The following questions were presented on 2026-12-24. Answers are pending.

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
