# Changelog

All notable changes to TheStars are documented in this file. The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow Semantic Versioning 2.0.0 (pre-1.0 API details may evolve).

## [Unreleased]

### Changed

- Star rendering now uses deterministic GPU visibility compaction: 256-thread local scans, a block-total scan, and catalog-order scatter feed an indirect draw. The original star order and bit-identical output are preserved without atomic-append ordering or CPU readback; all resources are preallocated and Star Splat timing includes compaction.
- The bundled HYG-only `RealSky.bin` now uses neutral catalog rotation `(0, 0, 0)` instead of the KSP-specific orientation; its 109,400 star records are unchanged. Existing generator sessions retain their saved rotation until reset.
- Star Splat Optimization A/B S1: star quad draw uses a 4-vertex triangle strip (`D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP`, `DrawInstanced(4, ...)` in the star pass only) with 4-corner mapping `(0,0),(1,0),(0,1),(1,1)` and `vertexID` bound `>= 4u` culling guard, producing the same two triangles as the previous 6-vertex triangle list. Projection, PSF, rotation, flux, validation, state restoration, and statistics unchanged.
- Rendering Optimization A/B E7: zero-intensity Soft HDR fast path — when `BloomMode::SoftHdr` and `BloomIntensity == 0.0`, skip Soft prefilter and horizontal/vertical blur uploads/draws while retaining `SoftComposite` for output transforms and preview factors (binding `HdrTarget` SRV at `t1` so the `* 0` bloom term is exact zero). Active GPU timer pass mask and `BenchmarkRunner` `expectedActive` become `StarSplat` + `Composite` only (`expectedActive` now uses actual scenario `BloomIntensity`); bloom passes report invalid/`0.0` with zero samples. Nonzero Soft and Classic unchanged. Added custom-only `TheStarsBenchmark --bloom-intensity <0..2>` selector (`referenceGrade=false`).
- Rendering Optimization A/B E6: added opt-in visible-count refresh interval control (`D3D11Renderer::SetMinimumVisibleCountRefreshInterval` / `GetMinimumVisibleCountRefreshInterval`, finite `>= 0` ms, default `0` preserves every-change behavior) and `RenderStatistics::VisibleCountValid`. Camera-only changes within a positive interval reuse the cached count with `VisibleCountValid = false` while `CountsValid`/`CatalogStarCount` are unchanged; first/discrete changes and `ResetStatistics` always produce a fresh count. Generator selects `250 ms` and hides the Performance `Visible Stars` row while stale; export suppresses internal visible-count work and benchmark only samples fresh visible counts.
- Rendering Optimization A/B E2: Soft HDR `BlurX`/`BlurY` pixel shaders use paired bilinear sampling (tap pairs `(1,2)` through `(13,14)` with combined weight/offset and tap `15` unpaired, `17` fetches/pixel instead of `31`); Gaussian weights and `BloomSpread` scaling preserved. Pass structure and pass masks unchanged.
- Rendering Optimization A/B E1: folded half-resolution bloom upscale into `SoftComposite` (samples half-resolution blurred bloom directly with the linear sampler at the same UV) and removed the separate full-resolution bloom target, upscale pixel shader/draw, and upscale constant-buffer upload. `RenderPass::Upscale` is retained for source compatibility and reported inactive (`PassGpuTimeValid=false`, `PassGpuTimeMs=0.0`, zero benchmark pass samples). Classic mode is unchanged.

## [0.1.0] - 2026-12-25

Initial public 0.1.0 release of the TheStars C++20 / HLSL real-sky and procedural starfield library, the standalone TheStars Generator for Windows x64 (Direct3D 11 / Win32 / Dear ImGui), native catalog and benchmark tools, and Python standard-library catalog tools.

### Added

- **Core catalog domain (`TheStars::Core`)**: catalog metadata, star records with origin-qualified source IDs, strict `CatalogValidator`, deterministic `ProceduralCatalogGenerator` with versioned recipes and 22 canonical generation settings, coordinate/color utilities, render settings, camera state, and image types with zero third-party dependencies.
- **Native `STRC` catalog format**: `STRC` v4/v5/v6 binary reader, canonical v6 writer, header/record/UTF-8/unit-direction/hero-count/finite-value validation, golden binary fixtures, and truncation/corruption rejection.
- **D3D11 renderer (`TheStars::D3D11`)**: caller-owned device/context/RTV contract, additive star splats with caller state restoration, `Angular` optical sizing and `Legacy` fixed-pixel sizing (default `0.5 px` Legacy sigma), Classic and Soft HDR bloom pipelines, Off/ACES tonemapping, Linear/sRGB output transforms, extinction and dimming settings, six-face cubemap rendering and float readback, nonblocking GPU timestamp/profiling timers with deferred query validity, and D3D11 device-removal detection/latching.
- **Application and infrastructure services**: `StrcCatalogRepository`, JSON recipe/settings/session repositories (nlohmann/json privately linked), atomic file replacement, `CatalogLoader`/`CatalogPublisher` with fresh runtime catalog IDs, `GeneratorPresenter` use-case state machine, and versioned settings/session schemas (`assets/config/*.schema.json`).
- **TheStars Generator desktop app**: DPI-aware `1600 x 900` window (minimum `1024 x 640`), real-sky `RealSky.bin` startup default (109,400 stars, 492 heroes, HYG CC BY-SA 4.0), Starfield / Performance / Export tabs, menu bar, notifications/toasts, error and confirmation modals, right-mouse look, wheel zoom, `Home` camera reset, `Esc` capture release, `F1` panel hide/show, and ImGui mouse/keyboard capture routing.
- **Responsive procedural authoring**: background worker generation with cooperative cancellation and newest-request-wins supersession, unsaved-change review, read-only protection with explicit unlock confirmation, and recipe load/save/apply.
- **Catalog and cubemap export**: WIC PNG encoder, six-face cubemap export (`PX`/`NX`/`PY`/`NY`/`PZ`/`NZ`) with optional complete JSON recipe, atomic per-file writes, and overwrite confirmation. JSON generation recipe sidecars preserve reproducibility where `STRC` v6 omits generation fields.
- **Native CLI tools**: `TheStarsGenerator --version` / `--smoke`, `TheStarsGenerate <recipe.json> <output.bin> [--overwrite]` deterministic recipe-to-catalog generation, and `TheStarsBenchmark` (`--smoke` 16 scenarios, `--full` 32 scenarios, `--driver hardware|warp`, structured JSON/CSV/Markdown reports).
- **Python catalog tools**: `tools/convert_hyg.py` (HYG v42 CSV / `.csv.gz` to `STRC` v6 with strict and non-strict modes, Sol and distance filters, Y flip, brightest-first magnitude sort, limit, hero flags, and source-ID uniqueness), `tools/validate_catalog.py`, `tools/build_real_sky.py`, and `tools/build_expanded_sky.py` (nested 250k/400k builders and deterministic `.csv.gz` packaging).
- **Bundled sky data**: `assets/catalogs/RealSky.bin` (HYG-only, CC BY-SA 4.0) plus expanded HYG v42 + Tycho-2 `hyg_v42_tycho2_250k.bin` and `hyg_v42_tycho2_400k.bin` (CC BY-SA 4.0 + Tycho-2 CC BY-NC 3.0 IGO NonCommercial) with source CSV and verbatim attribution notices.
- **Relocatable CMake package and release archive**: exported targets `TheStars::Core`, `TheStars::Application`, `TheStars::D3D11`, and imported executable target `TheStars::TheStarsGenerator` under `lib/cmake/TheStars`; static libraries, 21 public headers, full `assets/`, guides and screenshots under `docs/`, MinimalD3D11 sample sources, Python catalog tools, package-specific README, and third-party notices in `TheStarsGenerator-0.1.0-win-x64.zip` (see [docs/INTEGRATION.md](docs/INTEGRATION.md) and [docs/GENERATOR.md](docs/GENERATOR.md)).
- **Documentation and automated audits**: complete integration, generator, catalog, performance, and validation guides; 3 real 1600x900 generator screenshots; complete 184-ID Section 7 string inventory (referenced or explicitly reserved with reason/owner); Python mechanical link/anchor, CMake target/export scope, license notice, and PNG audit tests; retained hardware benchmark and C39 native audit reports.

### Changed

- Procedural authoring settings are responsive and worker-backed rather than blocking the UI thread during generation; stale worker results are discarded instead of published.
- Fresh generator installs default to `Legacy` star sizing with `0.5 px` Legacy pixel sigma (sharper point stars at default zoom) rather than an unscaled wide default.
- Release install rules stage a package-specific `README.md` and install `docs/` guides/images, MinimalD3D11 example sources, and Python catalog tools while keeping `TheStars::Infrastructure` and the packaging script itself out of the exported binary package.

### Fixed

- Folder picker dialog visibility and ownership so native folder selection stays in front of the generator window.
- Catalog rotation edits not persisted to saved catalog/session state on clean exit.
- Renderer allocation failure paths hardened (C39) including failure-injection cleanup and zero steady-state render heap allocation checks.
- Nonblocking GPU timer ring starvation avoided in the benchmark loop by event-query ring synchronization with bounded nonblocking drains, deduplicating samples by frame sequence.

### Data and Licensing Notes

- Code is MIT (`LICENSE`); full Dear ImGui (`1ddd7ee13d12cf2663ca175141e38398fab39711`) and nlohmann/json (`55f93686c01528224f448c19128836e7df245f72`) MIT license texts are embedded in `THIRD_PARTY_NOTICES.md`.
- `RealSky.bin` is HYG Database v42 data by Astronexus (with ESA Hipparcos data) under CC BY-SA 4.0 (`DATA_LICENSE.txt`).
- Expanded 250k/400k binaries and `hyg_v42_tycho2_400k.csv.gz` combine HYG CC BY-SA 4.0 with Tycho-2 CC BY-NC 3.0 IGO and carry a **NonCommercial** restriction (not CC BY-SA-only). They are intentionally included in this release package with prominent terms and all notices.

### Known Nonblocking Notes

- In the generator UI, **Help -> Documentation** opens the About modal and the About project URL is displayed as colored text (not a clickable link).
- On export completion the Export tab label shows raw `status.exportComplete` text with `{path}` placeholders while the bottom status bar and toast show the formatted path; error modals use the `Cancel` button label to dismiss (no separate Retry/Recreate Renderer buttons).
- Device removal in the generator requires restarting the app to recreate the renderer; C++ consumers can destroy and recreate `D3D11Renderer` as documented in `docs/INTEGRATION.md`.
