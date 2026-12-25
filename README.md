# TheStars

TheStars is an embeddable real-time C++ and HLSL library for rendering the real sky and deterministic procedural starfields. Its catalog types, generation algorithms, coordinate/color utilities, HLSL, and rendering contracts are designed for direct integration or selective adaptation by other real-time rendering projects.

The repository also contains catalog conversion tools and TheStars Generator, a standalone DirectX/Dear ImGui reference consumer for preview, authoring, save/load, profiling, and cubemap-face export.

## Current Status

Implementation is in progress. TheStars Generator now launches an interactive DPI-aware Win32/D3D11/Dear ImGui window with a real-sky starfield, menu, settings/export/performance tabs, viewport navigation, catalog actions, responsive worker-backed procedural generation with cooperative cancellation and newest-request-wins supersession, synchronous six-face export, and versioned settings/session persistence. Canonical catalog/settings contracts, native STRC I/O, the HYG conversion and validation Python CLIs, and the bundled `RealSky.bin` asset are implemented and tested.

- [Approved design specification](.flybywire/finished/2026-12-24_DesignSpec_TheStars/DESIGN_SPEC.md)
- [Planning worksheet](.flybywire/finished/2026-12-24_NewProject_TheStars/PLANNING_WORKSHEET.md)
- [Implementation plan](.flybywire/finished/2026-12-24_NewProject_TheStars/IMPLEMENTATION_PLAN.md)
- [Agent instructions](AGENTS.md)

## Requirements

- Windows 10/11 x64 for the generator and D3D11 renderer.
- MSVC with C++20 and Visual Studio 18 2026 for the supplied preset.
- CMake 3.28+.
- Windows SDK 10.0.22621+.
- Python 3.11+ for catalog tools and their tests.

The portable Core target uses only the C++ standard library.

## Configure, Build, and Test

With CMake on `PATH`:

```bash
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
```

On the current development machine, CMake is bundled with Visual Studio rather than on `PATH`. In Git Bash, use:

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug
"$CTEST" --preset windows-msvc-debug
```

Run the bootstrap executable with:

```bash
./build/windows-msvc/Debug/TheStarsGenerator.exe --version
```

Expected output:

```text
TheStars Generator 0.1.0
```

## TheStars Generator Usage

Run `TheStarsGenerator` from the build directory or from an installed package `bin/` directory:

```text
TheStarsGenerator              # opens interactive window (default client 1600x900, minimum 1024x640)
TheStarsGenerator --version    # prints exact "TheStars Generator 0.1.0" and exits 0
TheStarsGenerator --smoke      # runs fixed verification frames on the bundled real sky and exits 0
```

- `--version` does not open a window or initialize COM. Invalid arguments exit with status `2` and print usage on stderr. Interactive windowed startup failure or clean-exit persistence failure exits with status `1` and a diagnostic on stderr.
- Startup loads `settings.json` and `session.json` from `%APPDATA%/TheStars/` (version schema `1`) and restores the saved catalog when present. Missing or invalid settings/session fall back to defaults and the bundled `assets/catalogs/RealSky.bin` (`109,400` stars, catalog rotation `(290, 0, 23.33)`). Clean exit atomically saves both files; files are never written to the current working directory.
- Layout: 28 px top menu bar, 24 px bottom status bar, full remaining viewport (always rendering the active sky — there is no starfield enable toggle), and an opaque right settings panel defaulting to `380 px` (resizable `320–520 px`) with `Starfield`, `Export`, and `Performance` tabs. Starfield sections run in order: Star Catalog, Rendering (including catalog rotation), Main Generation, Advanced Generation.
- Export defaults to `Documents/TheStars/Exports` when no folder is saved. Export and Save overwrite prompts use confirmation dialogs; destructive Delete and Read-Only Unlock require confirmation and cannot target the bundled `RealSky.bin`.
- **Save / Save As persist catalog rotation and explicit unlock**: saving writes the current view rotation into the saved catalog's immutable metadata (preserving ID, recipe version, star records, display name, origin, and provenance) and publishes the saved snapshot as active on owner-thread publication success. Explicit **Unlock for Editing** followed by a successful save also persists `ReadOnly = false`; protected Save As copies keep `ReadOnly = true` while still saving current rotation, and protected in-place Save remains rejected. Successful save clears unsaved/dirty state (rotation edits track dirty independently and revert cleanly), resets temporary unlock, and updates matching catalog-list metadata; repository or publication failures preserve prior active/publisher/path/protection/dirty state.
- Fresh sessions default Star Size Mode to **Legacy** with `LegacyPixelSigma = 0.5 px` (fixed screen-space point-source Gaussian sigma that stays sharp during zoom, matching the KSP constant-pixel profile); **Angular** sizing remains selectable. Fresh sessions start at `60°` vertical FOV and zoom multiplicatively between `1°` and `100°` (`60°` inward notch gives `57°`); existing valid sessions restore their saved star size mode, render settings, and camera FOV unchanged without a schema-version change (`schemaVersion` stays `1`).
- `--smoke` never writes the real user `%APPDATA%`: it uses an isolated temporary app-data root unless `THESTARS_SMOKE_APPDATA_DIR` is set (treated as the app-data base containing `TheStars/`). Setting `THESTARS_PREVIEW_BMP_PATH` during `--smoke` writes a top-down 32-bit BMP of the rendered real sky and UI to that explicit path. Tests always set these paths to isolated temporary directories.

| Input | Action |
|---|---|
| Right mouse drag over viewport | Look (yaw/pitch); respects panel-aware bounds and ImGui mouse capture |
| Mouse wheel over viewport | Multiplicative vertical FOV zoom in `1–100°` (×`0.95` inward / ÷`0.95` outward per notch, clamped) |
| Esc | Release mouse capture |
| Home | Reset camera orientation and FOV |
| F1 | Show/hide settings panel and status bar (top menu bar remains available) |
| Ctrl+O | Load catalog dialog (quiet on Cancel) |
| Ctrl+S | Save active catalog (with overwrite confirmation when needed) |

Dear ImGui `WantCaptureMouse` / `WantCaptureKeyboard` / `WantTextInput` suppress viewport actions while interacting with widgets or text fields. Catalog uploads occur only when the active catalog snapshot changes; export uses the same public `D3D11Renderer` face pipeline. Procedural generation runs on a joined worker (`StandardGenerationExecutor` behind `GenerationJobQueue`); GPU timings are a later milestone (C37+), so GPU timing numbers are not claimed yet.

### Asynchronous Generate, Cancel, and Supersession

- **Generate Catalog** (`generation.generate`) validates the current editable recipe and submits it to `GenerationJobQueue`, then returns immediately without running generation on the UI thread. Submission is rejected for read-only catalogs or invalid settings without cancelling already-running work.
- The presenter pumps `GenerationJobQueue` once per frame on the renderer/UI owner thread **before** `BeginFrame`/ImGui rendering and catalog snapshot upload. Worker completion callbacks only buffer one current completion inside the queue; catalog publication (`CatalogPublisher`), presenter completion mutations, listener delivery, and `D3D11Renderer::SetCatalog` all happen on the owner thread.
- **Newest request wins**: clicking Generate while a job is running (`generation.generating` state text is shown alongside the button) submits a newer request, cancels running work cooperatively, and retains only the newest pending recipe. Superseded, stale, cancelled, duplicate, and late completions never replace the active catalog, base recipe, notifications, or error state. Generate stays labeled **Generate Catalog** and remains available during running work whenever the draft is valid and not read-only.
- Generation settings can be edited while a job runs. The presenter tracks the submitted recipe separately from both the editable draft and active base recipe: on accepted success the submitted recipe becomes the new base recipe; if the editable draft still differs from that base recipe, those edits are kept and generation returns to **Pending** (with the pending hint shown) instead of Idle. On success the generated catalog becomes active and unsaved (dirty, save path cleared).
- **Cancel** (`generation.cancel`, adjacent to Generate while a job runs, via `CancelGeneration()`) requests cooperative cancellation and is quiet: no error dialog or `LastError` entry is set, the previous valid catalog/path/dirty state and publisher snapshot are preserved, `status.generationCancelled` is reported as informational feedback, and generation returns to Pending if the draft differs from the active base recipe or Idle otherwise. Worker-reported `ErrorCode::Cancelled` outcomes use the same quiet path.
- Generation failure (non-cancel) also preserves the previous valid catalog, path, dirty state, and publisher snapshot and returns to Idle or Pending by the unapplied draft while recording an actionable `LastError` and error notification. `NewProceduralSky`, `LoadCatalog`, `DeleteActiveCatalog`, `RestoreSession`, and shutdown cancel/invalidate outstanding work so late results cannot overwrite the newly selected state; Save/Export/Settings actions do not cancel generation.
- Reported generation elapsed milliseconds (`status.generationComplete` `{milliseconds}` and `LastGenerationElapsedMs`, also shown in the Performance tab `CPU Generation` row) measure **submission-to-owner-completion (drain) latency** with `std::chrono::steady_clock`: wall time from accepted `Generate()` submission to owner-thread `PumpGeneration()` completion delivery. This includes worker execution, cooperative cancellation/safe-point checks, and queue/owner pump scheduling latency; it is not isolated generator-loop CPU time and not GPU timing. `GenerationProgress` is `0.0` while submitted/failed/cancelled and `1.0` after accepted success (no per-percent progress is emitted).
- Explicit clean-exit shutdown calls `ShutdownGeneration()`, which cancels active work, removes the queue completion listener, and shuts down/joins the executor before final `settings.json`/`session.json` persistence; presenter/queue/executor destructors repeat idempotent shutdown on every exit path.

### Interactive session cleanup and `--smoke` responsiveness checks

- In interactive mode without `--smoke`, settings and session are read from `%APPDATA%/TheStars/`. Automated sessions set process `APPDATA` to an isolated temporary directory so real user `%APPDATA%` is never touched.
- `--smoke` keeps its fixed 5-frame real-sky verification and exact stdout summary line, and additionally runs deterministic gate-based worker checks (using a `StandardGenerationExecutor` work wrapper around the real `ProceduralCatalogGenerator` in smoke mode only) that render multiple frames while generation is blocked, exercise quiet Cancel with unapplied draft Pending, supersede gated/displaced requests with a 100,000-star newest real generation, verify exact canonical parity with direct generation, and confirm worker join before session persistence. With `THESTARS_SMOKE_METRICS_PATH` set, the written JSON report includes both the C34 export/save review metrics and these raw `async*` responsiveness/cancellation/parity/shutdown metrics.

## Catalog Conversion and Validation Quick Start

Python 3.11+ standard-library tools convert HYG v42 CSV to checked `STRC` v6 catalogs and validate `STRC` v4–v6 files. Run from the repository root after CMake configure/build (outputs below go into the existing `build/` directory):

```bash
python tools/convert_hyg.py --input tests/data/synthetic_stars.csv --output build/doc_synthetic_limit2.bin --limit 2
python tools/validate_catalog.py build/doc_synthetic_limit2.bin
```

With an explicit local HYG v42 CSV path, a limited brightest-N conversion and validation is:

```bash
python tools/convert_hyg.py --input path/to/hyg_v42.csv --output build/real_limited.bin --limit 10000 --name "HYG v42 Sample"
python tools/validate_catalog.py build/real_limited.bin
```

For full option details (`--limit`, `--strict`, `--overwrite`, `--name`), full asset rebuild via `tools/build_real_sky.py`, and test/install commands, see [tools/README.md](tools/README.md).

`assets/catalogs/RealSky.bin` contains 109,400 real-sky stars (492 heroes) with catalog rotation `(290, 0, 23.33)` and is derived from the HYG Database v42 by Astronexus (including ESA Hipparcos data), licensed under CC BY-SA 4.0 (data license separate from TheStars' MIT code license). See [DATA_LICENSE.txt](DATA_LICENSE.txt) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Expanded HYG v42 + non-Hipparcos Tycho-2 catalogs are also packaged and validate out of the box (plain and `.csv.gz` CSV inputs are supported):

```bash
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_250k.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_400k.bin
```

Expanded files (`assets/catalogs/hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`, and `assets/data/hyg_v42_tycho2_400k.csv.gz`) combine HYG CC BY-SA 4.0 data with Tycho-2 data under **CC BY-NC 3.0 IGO (NonCommercial restriction)** — they are not CC BY-SA-only. See [DATA_LICENSE.txt](DATA_LICENSE.txt) and [tools/README.md](tools/README.md).

## Procedural Catalog Generation (TheStarsGenerate)

`TheStarsGenerate` is a native CLI (`tools/generate_catalog.cpp`, CMake target `TheStarsGenerate`) that loads a complete versioned JSON generation recipe, runs the deterministic C17 procedural generator, and writes a checked `STRC` v6 catalog atomically.

Syntax and exit codes:

```text
TheStarsGenerate <recipe.json> <output.bin> [--overwrite]
```

- Exit `0` on success; prints `Generated <count> stars to <output.bin>` on stdout.
- Exit `1` on recipe load/validation failure, generation failure, missing output parent directory, or I/O/overwrite failure; actionable errors go to stderr.
- Exit `2` on usage errors (wrong argument count, unknown flag, or empty paths); usage line goes to stderr.
- Without `--overwrite`, an existing output file is preserved and the command fails with exit `1`. Parent directories are never created automatically.
- Generated catalogs have `50,000` stars, `128` heroes, and `STRC` v6 header flags `6` (`HasCustomName` + `IsProcedural`, `ReadOnly` clear) for `assets/config/default.recipe.json`.

Recipe files (`assets/config/recipe.schema.json`, `assets/config/default.recipe.json`) are JSON with root keys `schemaVersion` (`1`), `algorithmVersion` (`1`), and `settings`. `settings` contains all 22 `generation.*` descriptor IDs (such as `generation.algorithmVersion`, `generation.seed`, `generation.count`) with no missing or unknown keys. Only schema version 1 and algorithm version 1 are accepted; unsupported versions return an explicit error rather than migrating or applying defaults.

Run from the repository root in Git Bash (creates an isolated `build/procedural` build tree and writes `build/user_procedural.bin`; the first configure downloads the pinned nlohmann/json commit once):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural
"$CMAKE" --build build/procedural --config Release --target TheStarsGenerate
./build/procedural/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/user_procedural.bin --overwrite
python tools/validate_catalog.py build/user_procedural.bin
```

Expected output ends with:

```text
Generated 50000 stars to build/user_procedural.bin
Validation passed: build/user_procedural.bin (50000 stars).
```

### Offline / vendored nlohmann/json builds

nlohmann/json is pinned to commit `55f93686c01528224f448c19128836e7df245f72` (`v3.12.0`) via CMake `FetchContent` and used privately by Infrastructure only. To build without network access, point `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` at a local nlohmann/json checkout at that commit (containing `include/nlohmann/json.hpp`) and set `FETCHCONTENT_FULLY_DISCONNECTED=ON`:

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural-offline \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="C:/path/to/nlohmann-json" \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON
"$CMAKE" --build build/procedural-offline --config Release --target TheStarsGenerate
./build/procedural-offline/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/user_procedural.bin --overwrite
python tools/validate_catalog.py build/user_procedural.bin
```

`FETCHCONTENT_FULLY_DISCONNECTED=ON` performs no download or update step; use it with `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` (or only after the build directory has already populated the dependency). To share one downloaded checkout across multiple build directories, set `-DFETCHCONTENT_BASE_DIR=<shared-cache-dir>`.

Release commands:

```bash
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

## Repository Layout

- `include/TheStars/` — public Core and D3D11 headers.
- `src/Core/` — standard-library-only domain logic.
- `src/Application/` — use cases and abstractions.
- `src/Infrastructure/` — file formats, rendering, export, UI, and platform implementations.
- `shaders/` — reusable HLSL source.
- `tools/` — Python conversion and validation CLIs.
- `assets/` — catalogs, configuration, data, and templates.
- `examples/` — external-consumer integrations.
- `tests/` — native, Python, golden-data, and rendering verification.
- `docs/` — integration and user documentation.
- `.flybywire/` — workflow sessions, research, environment, and indices.

## Dependencies

Core has no third-party dependencies. Infrastructure JSON persistence uses nlohmann/json `v3.12.0` pinned to immutable commit `55f93686c01528224f448c19128836e7df245f72` via FetchContent (header-only source population linked privately to Infrastructure; Core, Application, D3D11, and exported package targets never expose it). The generator uses Dear ImGui `v1.93.1` pinned to immutable commit `1ddd7ee13d12cf2663ca175141e38398fab39711` privately on `TheStarsGenerator` only (with build-time `fxc`-compiled precompiled ImGui DX11 shader blobs, so no runtime shader compiler is required). Versions and pins are recorded in `cmake/dependencies.cmake`; offline source overrides (`FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON`, `FETCHCONTENT_SOURCE_DIR_IMGUI`, `FETCHCONTENT_FULLY_DISCONNECTED`) are supported. An isolated offline build uses `-DFETCHCONTENT_SOURCE_DIR_IMGUI=<local-imgui-checkout> -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=<local-nlohmann-checkout> -DFETCHCONTENT_FULLY_DISCONNECTED=ON`.

## Licensing

Original code is available under the MIT license in `LICENSE`. HYG-derived real-sky catalogs are separately licensed under CC BY-SA 4.0 as described in `DATA_LICENSE.txt`. Third-party credits are recorded in `THIRD_PARTY_NOTICES.md`.
