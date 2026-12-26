# TheStars

TheStars is an embeddable real-time C++20 and HLSL library for rendering the real sky and deterministic procedural starfields on Direct3D 11. Its catalog types, generation algorithms, coordinate/color utilities, HLSL shaders, and rendering contracts are designed for direct integration or selective adaptation by other rendering projects.

The repository also includes standard-library Python catalog conversion/validation tools, a native procedural catalog CLI (`TheStarsGenerate`), a GPU benchmark CLI (`TheStarsBenchmark`), and TheStars Generator — a standalone Win32/DirectX 11/Dear ImGui reference application for preview, authoring, save/load, profiling, and cubemap-face export.

## Current Status

Version 0.1.0 is packaged for Windows x64 (`TheStarsGenerator-0.1.0-win-x64.zip` with an installable CMake package and a separate source archive). Implemented and tested: canonical catalog/settings contracts, native `STRC` I/O, `STRC` and HYG Python tools, deterministic worker-backed procedural generation with cooperative cancellation and newest-request-wins supersession, the interactive generator with settings/export/performance tabs and six-face export, `D3D11` renderer with nonblocking GPU timing, and bundled `RealSky.bin` (`109,400` real-sky stars) plus expanded `250k`/`400k` HYG+Tycho-2 catalogs.

Development entry points: [Agent instructions](AGENTS.md) and [approved design specification](.flybywire/finished/2026-12-24_DesignSpec_TheStars/DESIGN_SPEC.md).

## Features

- **Reusable library**: Core (`TheStarsCore`, standard-library-only) plus D3D11 renderer (`TheStarsD3D11`, `TheStars::Core` / `TheStars::D3D11` package targets) with explicit caller-owned device/context/RTV lifetime, state restoration, rotation, Gaussian PSF sizing (Legacy pixel or Angular arcminute), Classic and Soft HDR bloom, and six-face cubemap export.
- **Catalog tooling and assets**: `STRC` v4–v6 binary catalogs, HYG v42 CSV (and `.csv.gz`) conversion to `STRC` v6, validation, bundled HYG-only `RealSky.bin` and expanded catalogs, and versioned JSON generation recipes.
- **Reference applications**: interactive generator (save/unlock, asynchronous generation/cancel/supersession, performance panel, confirmation dialogs, isolated `--smoke` verification mode), procedural CLI, and benchmark CLI.

## Requirements

- Windows 10/11 x64 for the generator and D3D11 renderer (Core uses only the C++ standard library).
- Visual Studio 18 2026 MSVC with C++20, CMake `3.28+`, Windows SDK `10.0.22621+` with `fxc.exe`, and Python `3.11+` (standard library only) for catalog tools/tests.
- Full toolchain details, dependency pins, and offline options: [Building and dependencies guide](docs/BUILDING.md).

## Quick Configure, Build, and Test

With CMake and CTest on `PATH` from the repository root:

```bash
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
```

Release uses `cmake --build --preset windows-msvc-release` and `ctest --preset windows-msvc-release`. On this machine CMake/CTest are bundled with Visual Studio rather than on `PATH`; Git Bash full-path commands, individual target builds, offline builds, and troubleshooting are in [docs/BUILDING.md](docs/BUILDING.md).

Bootstrap check: `./build/windows-msvc/Debug/TheStarsGenerator.exe --version` prints `TheStars Generator 0.1.0`.

## Run TheStars Generator

From the build directory or an installed package `bin/` directory:

```text
TheStarsGenerator              # opens interactive window (default client 1600x900, minimum 1024x640)
TheStarsGenerator --version    # prints exact "TheStars Generator 0.1.0" and exits 0
TheStarsGenerator --smoke      # runs fixed real-sky verification frames and exits 0
```

- Interactive startup restores `settings.json`/`session.json` (schema version `1`) from `%APPDATA%/TheStars/` and falls back to bundled `RealSky.bin` (`109,400` stars, rotation `(290, 0, 23.33)`); clean exit atomically saves both. `--smoke` uses an isolated app-data root unless `THESTARS_SMOKE_APPDATA_DIR` is set.
- Fresh sessions default to Legacy `0.5 px` PSF sigma and `60°` vertical FOV (`1–100°` zoom); controls, save/unlock, export defaults, and `--smoke` environment variables are documented in the [Generator guide](docs/GENERATOR.md). Full flag/exit-code reference for `TheStarsBenchmark` is in [Performance and benchmarks](docs/PERFORMANCE.md).

## Documentation Index

- [Building, dependencies, and troubleshooting](docs/BUILDING.md) — detailed requirements, CMake presets, machine CMake paths, offline FetchContent, target builds, and build/test troubleshooting.
- [Consumer integration guide](docs/INTEGRATION.md) — CMake targets, `find_package` example, coordinates, render settings, state/thread/device-loss contracts, profiling API.
- [Generator user guide](docs/GENERATOR.md) — controls, workflows, defaults, save/unlock, async generation, export, dialogs, performance tab, licensing.
- [Catalogs and tools](docs/CATALOGS.md) — `STRC` v4–v6 format, Python conversion/validation CLIs, `TheStarsGenerate` and recipes, determinism, data licensing. Also see the [catalog tools README](tools/README.md).
- [Performance and benchmarks](docs/PERFORMANCE.md) — timing definitions, deferred query validity, `TheStarsBenchmark` commands/matrices/reports, reference measurements.
- [Validation and string inventory](docs/VALIDATION.md) — verification commands, retained evidence locations, package/consumer checks, and the Section 7 string audit. Also see the [MinimalD3D11 example README](examples/MinimalD3D11/README.md).

Installed packages and `TheStarsGenerator-0.1.0-win-x64.zip` install `docs/` guides/images and Python tools and install `cmake/PackageREADME.md` as root `README.md` so package README links resolve inside the extracted folder.

## Repository Overview

- `include/TheStars/` — public Core and D3D11 headers; `shaders/` — reusable HLSL source.
- `src/Core/` — standard-library-only domain logic; `src/Application/` — use cases and interfaces; `src/Infrastructure/` — file formats, D3D11 rendering, export, UI, and platform code.
- `tools/` — Python catalog CLIs and native benchmark/generate CLI sources; `assets/` — catalogs, configuration, data, and templates.
- `examples/` — external consumer samples; `tests/` — native, Python, golden-data, and rendering tests; `docs/` — user, build, and integration guides; `.flybywire/` — workflow sessions and indices.

## Licensing

- **Code**: original code is MIT-licensed ([LICENSE](LICENSE)). Full third-party MIT texts for Dear ImGui and nlohmann/json are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- **HYG-only data** (`assets/catalogs/RealSky.bin`): derived from HYG Database v42 by Astronexus (including ESA Hipparcos data), licensed **CC BY-SA 4.0** (<https://creativecommons.org/licenses/by-sa/4.0/>, source <https://github.com/astronexus/HYG-Database>). Attribution and ShareAlike apply; no Tycho-2 NonCommercial restriction applies to `RealSky.bin`.
- **Expanded HYG + Tycho-2 data** (`hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`, `assets/data/hyg_v42_tycho2_400k.csv.gz`): combine HYG v42 (**CC BY-SA 4.0**) with **Tycho-2** (**CC BY-NC 3.0 IGO**, <https://creativecommons.org/licenses/by-nc/3.0/igo/>, source <https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259>) and are **not CC BY-SA-only** — the **NonCommercial restriction** applies.
- **Scope and notices**: `cmake --install` copies all of `assets/`, so install trees contain NonCommercial expanded data even though default `RealSky.bin` is HYG-only. Retain `LICENSE`, [DATA_LICENSE.txt](DATA_LICENSE.txt), and `THIRD_PARTY_NOTICES.md` on redistribution; procedural catalogs not derived from HYG are original works (`DATA_LICENSE.txt`). Full terms: [CATALOGS.md](docs/CATALOGS.md) and `DATA_LICENSE.txt`.
