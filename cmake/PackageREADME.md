# TheStars Generator and Library — 0.1.0 Windows x64 Package

> **Data license notice — NonCommercial data included in this package**
>
> This package deliberately includes expanded HYG v42 + Tycho-2 catalogs and source CSV (`assets/catalogs/hyg_v42_tycho2_250k.bin`, `assets/catalogs/hyg_v42_tycho2_400k.bin`, and `assets/data/hyg_v42_tycho2_400k.csv.gz`). Those files contain Tycho-2 data under **CC BY-NC 3.0 IGO** with the **NonCommercial restriction** in addition to **HYG CC BY-SA 4.0** terms; they are **not CC BY-SA-only** and **not CC BY-SA 4.0-only**. NonCommercial use only applies to the Tycho-2 portions and combined expanded datasets. Bundled default `assets/catalogs/RealSky.bin` is HYG-only (**CC BY-SA 4.0**) and has no Tycho-2 NonCommercial restriction. Project source code is licensed under the **MIT License**.
>
> - HYG Database (Astronexus, includes ESA Hipparcos data): **CC BY-SA 4.0** — <https://creativecommons.org/licenses/by-sa/4.0/> — source <https://github.com/astronexus/HYG-Database>
> - Tycho-2 Catalogue (Hog E. et al., CDS VizieR `I/259/tyc2`): **CC BY-NC 3.0 IGO** — <https://creativecommons.org/licenses/by-nc/3.0/igo/> — catalog <https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259>
> - Full attribution, share-alike, NonCommercial terms, and verbatim notices: [DATA_LICENSE.txt](DATA_LICENSE.txt), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), `assets/data/hyg_v42_tycho2_NOTICE.txt`, and `assets/data/Tycho2_ReadMe.txt`. Keep all notice files with any redistribution.

`TheStars` is a C++20 and HLSL library for rendering real-sky and deterministic procedural star catalogs on Direct3D 11, together with the standalone DirectX 11 / Win32 / Dear ImGui reference generator, native catalog/benchmark executables, and standard-library Python catalog tools. No KSP, Unity, game installation, network access, or Dear ImGui runtime package is needed to run the generator from this extracted folder.

## Package Layout

Extract `TheStarsGenerator-0.1.0-win-x64.zip` to any user-writable directory. Inside the top-level `TheStarsGenerator-0.1.0-win-x64/` folder (the package root, `<package-root>`):

```text
TheStarsGenerator-0.1.0-win-x64/
  bin/
    TheStarsGenerator.exe       Interactive generator and --version/--smoke CLI
    TheStarsGenerate.exe        Procedural recipe -> STRC v6 catalog CLI
    TheStarsBenchmark.exe       Hardware/WARP benchmark CLI (--version/--smoke/--full)
  include/TheStars/             21 public C++ headers (Core and D3D11)
  lib/
    TheStarsCore.lib, TheStarsApplication.lib, TheStarsD3D11.lib
    cmake/TheStars/             Relocatable TheStarsConfig.cmake and exported targets
  assets/
    catalogs/                   RealSky.bin (109,400 stars) + expanded 250k/400k catalogs
    config/                     Default recipe, schemas, default settings
    data/                       Expanded source .csv.gz and verbatim license notices
  docs/                         Six guides and docs/images/ real generator screenshots
  examples/MinimalD3D11/        Minimal external renderer sample sources and README
  tools/                        Python 3.11+ stdlib catalog CLIs and tools README
  README.md                     This file
  LICENSE, DATA_LICENSE.txt, THIRD_PARTY_NOTICES.md, CHANGELOG.md
```

The package root is the CMake install prefix (`<install-prefix>` in [docs/INTEGRATION.md](docs/INTEGRATION.md)): `lib/cmake/TheStars/TheStarsConfig.cmake` is directly under the extracted wrapper folder, and `<exeDir>/../assets/catalogs/` resolves both bundled `RealSky.bin` and the expanded `400k` benchmark catalog. Keep `bin/` and `assets/` in this relative arrangement.

## Quick Start (from the Extracted Package Root)

All commands below run from `<package-root>` in Git Bash. Pass an external writable folder (outside the package) for generated files so the extracted package stays clean and read-only-safe.

```bash
# 1. Generator version and fixed 5-frame real-sky smoke (isolated app-data + output paths):
export PKG_ROOT="$(pwd -W)"
mkdir -p /tmp/thestars_pkg_check
export SMOKE_OUT="$(cygpath -m /tmp/thestars_pkg_check)"
THESTARS_SMOKE_APPDATA_DIR="$SMOKE_OUT/appdata" \
THESTARS_PREVIEW_BMP_PATH="$SMOKE_OUT/preview.bmp" \
THESTARS_SMOKE_METRICS_PATH="$SMOKE_OUT/metrics.json" \
  ./bin/TheStarsGenerator.exe --smoke
./bin/TheStarsGenerator.exe --version

# 2. Interactive generator on bundled real sky (APPDATA isolated to temp folder):
mkdir -p /tmp/thestars_appdata
APPDATA="$(cygpath -m /tmp/thestars_appdata)" ./bin/TheStarsGenerator.exe
```

Expected `--version` stdout is `TheStars Generator 0.1.0`. Expected `--smoke` stdout (exit `0`, stderr empty) is:

```text
smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1
```

To open a specific bundled catalog interactively on first launch, set `activeCatalogPath` in an isolated session file (see [docs/GENERATOR.md](docs/GENERATOR.md)) or use the generator's **File -> Load Catalog...** dialog to pick `<package-root>/assets/catalogs/hyg_v42_tycho2_250k.bin` or `hyg_v42_tycho2_400k.bin`.

### Catalog Generation and Validation (Native and Python)

`TheStarsGenerate` has no `--version` or `--smoke` flag: its documented interface is `TheStarsGenerate <recipe.json> <output.bin> [--overwrite]` (bad arguments exit `2` with its usage line). Copy `default.recipe.json` to an external working folder first if you want to edit settings, and never write test outputs over bundled `assets/` files.

```bash
mkdir -p "$SMOKE_OUT/gen"
./bin/TheStarsGenerate.exe assets/config/default.recipe.json "$SMOKE_OUT/gen/catalog.bin"
# Second run without --overwrite refuses (exit 1) and preserves the existing file:
python tools/validate_catalog.py "$SMOKE_OUT/gen/catalog.bin"
./bin/TheStarsGenerate.exe assets/config/default.recipe.json "$SMOKE_OUT/gen/catalog.bin" || echo "overwrite refused rc=$?"

# HYG CSV -> STRC v6 conversion and validation with package Python tools (Python 3.11+, stdlib only):
python tools/convert_hyg.py --help
python tools/validate_catalog.py assets/catalogs/RealSky.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_250k.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_400k.bin
```

Full Python CLI options (`convert_hyg.py`, `validate_catalog.py`, `build_expanded_sky.py`, `build_real_sky.py`) are in [tools/README.md](tools/README.md) and [docs/CATALOGS.md](docs/CATALOGS.md). Note that Python unit tests and `tests/data/*.csv` live in the separate source archive, not in this binary package.

### Benchmarks (`TheStarsBenchmark`)

```bash
./bin/TheStarsBenchmark.exe --version
./bin/TheStarsBenchmark.exe --smoke --driver hardware --output-dir "$SMOKE_OUT/bench_smoke"
./bin/TheStarsBenchmark.exe --full --driver hardware --output-dir "$SMOKE_OUT/bench_full"
```

Each run writes `benchmark_report.json`, CSVs, and a Markdown summary into its `--output-dir` (pass `--overwrite` to replace an existing report set). `--smoke` runs `16` scenarios (`referenceGrade=false`); `--full --driver hardware` runs all `32` scenarios on hardware and sets `referenceGrade=true` for a Release build. See [docs/PERFORMANCE.md](docs/PERFORMANCE.md).

## C++ Library Integration (`find_package`)

Consumers link exported targets `TheStars::Core` and `TheStars::D3D11` (`TheStars::Application` archive is also installed/exported; its C++ headers and `TheStars::Infrastructure` remain source-tree-only facilities). Point `CMAKE_PREFIX_PATH` at `<package-root>` and configure from your own external build directory:

```bash
cmake -S <your-consumer-src> -B <your-consumer-build> -G "Visual Studio 18 2026" -A x64 \
  -DCMAKE_PREFIX_PATH="<package-root>"
cmake --build <your-consumer-build> --config Release
```

A complete copy-paste `CMakeLists.txt` and `main.cpp` consumer (creates a procedural catalog with Core, renders with caller-owned D3D11, checks cubemap readback, no generator dependency) is in [docs/INTEGRATION.md](docs/INTEGRATION.md) §2.

## Documentation and Example Index

- [Building, dependencies, and troubleshooting](docs/BUILDING.md) — detailed source-build requirements, CMake presets, machine tool paths, offline FetchContent options, target builds, and build/test troubleshooting. (Prebuilt package usage is covered above; this guide applies when building from source.)
- [Consumer integration guide](docs/INTEGRATION.md) — CMake targets, `find_package` sample, coordinates, render settings, state restoration, device removal, profiling.
- [Generator user guide](docs/GENERATOR.md) — controls, menus, save/load, read-only protection, recipes, cubemap export, performance panel, troubleshooting, licensing.
- [Catalogs and tools](docs/CATALOGS.md) — `STRC` v4–v6 format, conversion/build scripts, procedural recipe rules, determinism, data licensing.
- [Performance and benchmarks](docs/PERFORMANCE.md) — timing definitions, query validity, benchmark schema, reference hardware measurements.
- [Validation and string inventory](docs/VALIDATION.md) — build/test/consumer verification entry points and the 184-ID string inventory.
- [Catalog tools README](tools/README.md) and [MinimalD3D11 example README](examples/MinimalD3D11/README.md) — tool flags and sample behavior. Note that `examples/MinimalD3D11/CMakeLists.txt` builds inside the full source tree (it links source-only `TheStars::Infrastructure` for local STRC loading); for an installed-package-only external build use the `TheStars::Core` + `TheStars::D3D11` consumer in [docs/INTEGRATION.md](docs/INTEGRATION.md).
- [CHANGELOG.md](CHANGELOG.md) — 0.1.0 release notes.

## Build and Dependency Notes

- Verified platform: Windows 11 x64, Visual Studio 18 2026 MSVC C++20, Windows SDK `10.0.26100.0`, D3D11 hardware device (AMD Radeon RX 6750 XT) and WARP.
- Prebuilt libraries and executables in this package already have shaders compiled and all code dependencies statically linked or bundled; Dear ImGui and nlohmann/json are used privately during build and are not needed on consumer include/link lines.
- Exact dependency pins: Dear ImGui `v1.93.1` commit `1ddd7ee13d12cf2663ca175141e38398fab39711`; nlohmann/json `v3.12.0` commit `55f93686c01528224f448c19128836e7df245f72`. Their full MIT texts are embedded in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License Summary

- Code: MIT License — see [LICENSE](LICENSE).
- Third-party code: Dear ImGui (MIT, Omar Cornut) and nlohmann/json (MIT, Niels Lohmann) full license texts in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Portions adapted from Cinematic Shaders (MIT, 2026 DGerry83).
- Real-sky data (`RealSky.bin`): HYG Database v42 by Astronexus (with ESA Hipparcos data), CC BY-SA 4.0 (attribution and ShareAlike apply).
- Expanded data (`250k`/`400k` `.bin` and `.csv.gz`): HYG CC BY-SA 4.0 + Tycho-2 CC BY-NC 3.0 IGO (**NonCommercial restriction** applies; combined data is not CC BY-SA-only). See [DATA_LICENSE.txt](DATA_LICENSE.txt).
