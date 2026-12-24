# TheStars

TheStars is an embeddable real-time C++ and HLSL library for rendering the real sky and deterministic procedural starfields. Its catalog types, generation algorithms, coordinate/color utilities, HLSL, and rendering contracts are designed for direct integration or selective adaptation by other real-time rendering projects.

The repository also contains catalog conversion tools and TheStars Generator, a standalone DirectX/Dear ImGui reference consumer for preview, authoring, save/load, profiling, and cubemap-face export.

## Current Status

Implementation is in progress. The generator executable supports `--version`; canonical catalog/settings contracts, native STRC I/O, the HYG conversion and validation Python CLIs, and the bundled `RealSky.bin` asset are implemented and tested. The remaining milestones are defined in the approved planning artifacts.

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

Core has no third-party dependencies. The generator will use Dear ImGui `v1.93.1`; Infrastructure JSON will use nlohmann/json `v3.12.0`. Versions are recorded in `cmake/dependencies.cmake` and dependency acquisition will be pinned before those components are introduced.

## Licensing

Original code is available under the MIT license in `LICENSE`. HYG-derived real-sky catalogs are separately licensed under CC BY-SA 4.0 as described in `DATA_LICENSE.txt`. Third-party credits are recorded in `THIRD_PARTY_NOTICES.md`.
