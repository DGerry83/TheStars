# TheStars Catalog Tools

See [docs/CATALOGS.md](../docs/CATALOGS.md) for the full `STRC` v4–v6 binary layout, catalog asset metadata table, procedural recipe rules, and HYG vs Tycho-2 data licensing details. See [docs/PERFORMANCE.md](../docs/PERFORMANCE.md) for full benchmark timing definitions and reference measurements.

Standard-library Python 3.11+ tools for converting HYG v42 CSV into checked `STRC` catalogs and validating catalog files. No third-party packages, network downloads, or fixed input paths are used by the tools.

**Where commands run**: every Python CLI in this directory also ships inside the binary release ZIP `TheStarsGenerator-0.1.0-win-x64.zip` under `TheStarsGenerator-0.1.0-win-x64/tools/` (alongside this README and `thestars/` modules). In the extracted binary package run `python tools/...` from the package root and write `--output` files to an external writable directory outside the package (create parent directories first, since `convert_hyg.py` requires an existing output parent). Commands below referencing `tests/data/`, `python -m unittest`, CMake presets, or `build_release_package.py` apply to a **source checkout / extracted source archive** (`TheStars-0.1.0-source.zip`) — `tests/` and the release ZIP builder script are intentionally not shipped in the binary ZIP. Use `PYTHONPATH=tools` when importing `thestars` modules directly from Python.

## Scripts

- `tools/convert_hyg.py` — converts one explicit HYG CSV (plain `.csv` or gzip `.csv.gz`) input to one `STRC` v6 real-sky catalog (`ReadOnly` flag set, `IsProcedural` flag clear, `HasCustomName` set when a non-empty display name is supplied, generation seed `42`, zero legacy generation params, rotation `(0, 0, 0)` and empty date unless set through the Python API).
- `tools/validate_catalog.py` — validates one explicit `STRC` v4/v5/v6 file (binary header/record checks plus origin-qualified source-ID uniqueness). Prints `Validation passed: {path} ({count} stars).` on success (exit `0`) and `Validation failed: {path}: {error}` on stderr on failure (exit `1`). Usage errors exit `2`.
- `tools/build_expanded_sky.py` — builds nested `hyg_v42_tycho2_250k.bin` and `hyg_v42_tycho2_400k.bin` from an explicit expanded CSV or `.csv.gz` through C12's `convert_hyg_catalog`; also provides `package_expanded_gzip` / `gzip_compress_deterministic` for deterministic gzip packaging.
- `tools/build_real_sky.py` — builds `RealSky.bin` through C12's `convert_hyg_catalog` with explicit approved metadata: display name `HYG v42 Full Catalog (Real Sky)`, rotation `(290, 0, 23.33)`, deterministic date `2026-12-24T00:00:00Z`, `ReadOnly` and `HasCustomName` set, `IsProcedural` clear. Never edits binary bytes directly.
- `thestars/` — reusable Python modules: `catalog_format.py` (checked `STRC` codec), `color.py` (Ballesteros/Tanner Helland/spectral helpers), `hyg_csv.py` (typed HYG row reader/transform), `reports.py` (report model and approved message formatters).

## Converter CLI options

| Option | Meaning |
|---|---|
| `-i`, `--input` | Required input HYG v42 CSV path. |
| `-o`, `--output` | Required output `STRC` path. Its parent directory must already exist. |
| `--name` | Optional catalog display name (max 63 UTF-8 bytes). Sets `HasCustomName` when non-empty. |
| `--limit` | Keep only the brightest `N` stars after sorting ascending by apparent magnitude; `0` (default) keeps all valid stars. Negative values are usage errors (exit `2`). |
| `--strict` | Fail on the first invalid input row (Sol and `dist >= 100000` pc remain domain filters). Default skips invalid rows and records diagnostics. |
| `--overwrite` | Replace an existing output file. Without it, existing outputs are preserved and the command fails with exit `1`. |

Generic forms:

```bash
python tools/convert_hyg.py --input path/to/hyg_v42.csv --output build/output.bin --name "My Sky" --limit 0
python tools/validate_catalog.py build/output.bin
```

## Runnable quick verification commands (from repository root)

The `build/` directory already exists after configuring/building CMake. These commands use a self-contained synthetic CSV (`tests/data/synthetic_stars.csv`) and write temporary files into `build/`:

```bash
python tools/convert_hyg.py --input tests/data/synthetic_stars.csv --output build/doc_synthetic_limit2.bin --limit 2
python tools/validate_catalog.py build/doc_synthetic_limit2.bin
```

Example with an explicit local HYG v42 CSV path (limited brightest 10,000 stars; substitute your own HYG CSV path and create the output parent directory first — works in both source checkout and binary package):

```bash
mkdir -p /tmp/thestars_tools_out
python tools/convert_hyg.py --input path/to/hyg_v42.csv --output /tmp/thestars_tools_out/real_limit10000.bin --limit 10000
python tools/validate_catalog.py /tmp/thestars_tools_out/real_limit10000.bin
```

Binary-package-only round-trip check (uses only files inside the extracted binary package — bundled expanded `.csv.gz` — plus an external temp output directory):

```bash
TMP_PKG_OUT="$(mktemp -d)"
python tools/convert_hyg.py --input assets/data/hyg_v42_tycho2_400k.csv.gz --output "$TMP_PKG_OUT/expanded_limit500.bin" --limit 500 --name "Expanded Package Smoke"
python tools/validate_catalog.py "$TMP_PKG_OUT/expanded_limit500.bin"
rm -rf "$TMP_PKG_OUT"
```

Remove temporary outputs after checking:

```bash
rm -f build/doc_synthetic_limit2.bin build/doc_real_limit10000.bin
```

## Native procedural catalog CLI (`TheStarsGenerate`)

`TheStarsGenerate` (`tools/generate_catalog.cpp`) generates deterministic procedural `STRC` v6 catalogs from complete versioned JSON recipes using `ProceduralCatalogGenerator` and `StrcCatalogRepository` over `WindowsFileSystem`. Recipe JSON is parsed and validated in `JsonRecipeRepository` using nlohmann/json pinned in `cmake/dependencies.cmake` (Infrastructure only). Recipes validate with Core `GenerationSettingsValidator` before generation and before save.

Syntax:

```text
TheStarsGenerate <recipe.json> <output.bin> [--overwrite]
```

| Item | Contract |
|---|---|
| Arguments | `<recipe.json>` input recipe path and `<output.bin>` output path are required. Optional `--overwrite` replaces an existing output. |
| Exit codes | `0` success; `1` runtime failure (missing/unreadable/malformed/unsupported recipe, generation failure, missing parent folder, write/overwrite refusal); `2` usage error (including `--help` or extra flags). |
| Stdout on success | Exact line `Generated <count> stars to <output.bin>` (path is the exact argument passed). |
| Stderr on failure | Actionable error (field name and message where available, or `--overwrite` hint on existing output). |
| Overwrite / folders | Existing output is left byte-identical when `--overwrite` is omitted. Parent directories are never created. Output is written via checked same-directory temp write, flush/close, and atomic replacement. |
| Output metadata | Default recipe yields `50,000` stars, `128` heroes, `STRC` v6 header flags `6` (`HasCustomName` + `IsProcedural`, `ReadOnly` clear). Same complete recipe produces byte-identical output across clean processes and Debug/Release builds. |

### Recipe JSON format

- `assets/config/default.recipe.json`: default complete `GenerationRecipe` fixture (also copied byte-identically at `tests/data/default.recipe.json`).
- `assets/config/recipe.schema.json`: JSON Schema Draft 2020-12 (`additionalProperties: false` at root and `settings`, canonical descriptor bounds for all 22 fields). Cross-field rules (`maxMagnitude > minMagnitude + 1.17`, `heroCount <= count / 4`, matching algorithm versions) are enforced by C++ `GenerationSettingsValidator` on every load and save.
- Root keys: exactly `schemaVersion` (`1`), `algorithmVersion` (`1`), `settings`.
- `settings` keys: all 22 `generation.*` descriptor IDs (for example `"generation.algorithmVersion"`, `"generation.seed"`, `"generation.count"`, `"generation.heroCount"`). Integer settings require JSON integer values; float settings accept JSON integer or float values and must be finite and within canonical bounds. No keys may be omitted or added.
- Unsupported `schemaVersion` or `algorithmVersion` returns `UnsupportedVersion` (no migration or default-filling); malformed JSON, wrong types, unknown/missing fields, and out-of-range values return `InvalidSettings`.

### Runnable `TheStarsGenerate` verification (Git Bash, from repository root)

Online configure (fetches the exact pinned commit `55f93686c01528224f448c19128836e7df245f72` at configure time only; no network access during generation or tests):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural
"$CMAKE" --build build/procedural --config Release --target TheStarsGenerate
./build/procedural/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/user_procedural.bin --overwrite
python tools/validate_catalog.py build/user_procedural.bin
rm -f build/user_procedural.bin
```

Offline configure with an existing local nlohmann/json checkout at the pinned commit (substitute your checkout path; must contain `include/nlohmann/json.hpp`):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural-offline \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="C:/path/to/nlohmann-json" \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON
```

- `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON`: skips git download/update and uses that source directory directly (name matches FetchContent declaration `nlohmann_json`).
- `FETCHCONTENT_FULLY_DISCONNECTED`: disables all FetchContent download/update steps. Use with `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` on a clean build tree, or alone only after the build tree has already populated nlohmann/json.
- `FETCHCONTENT_BASE_DIR`: optional shared FetchContent `_deps` cache location for reusing a populated checkout across build directories without re-cloning.
- Clean-tree offline note: on Windows root `CMakeLists.txt` always calls `thestars_acquire_imgui()` and declares `TheStarsGenerator` even when you build only `--target TheStarsGenerate`. On a **brand-new** build directory with no network access, also pass `-DFETCHCONTENT_SOURCE_DIR_IMGUI="C:/path/to/imgui"` (pinned commit `1ddd7ee13d12cf2663ca175141e38398fab39711`) or point `FETCHCONTENT_BASE_DIR` at a `_deps` cache where ImGui is already populated. The nlohmann-only command above also works without ImGui override if `imgui-src` is already present in that build directory's `_deps` or shared `FETCHCONTENT_BASE_DIR`.

## Building the bundled RealSky asset

Rebuild `assets/catalogs/RealSky.bin` from an explicit local HYG v42 CSV (pass `--overwrite` to replace an existing asset):

Generic form:

```bash
python tools/build_real_sky.py --input path/to/hyg_v42.csv --output assets/catalogs/RealSky.bin --overwrite
```

Explicit CSV command (source checkout asset rebuild; substitute your local HYG v42 CSV path — do not run with `--overwrite` against bundled package assets unless intentionally rebuilding an asset from its source CSV):

```bash
python tools/build_real_sky.py --input path/to/hyg_v42.csv --output assets/catalogs/RealSky.bin --overwrite
```

Validate the generated asset:

```bash
python tools/validate_catalog.py assets/catalogs/RealSky.bin
```

Expected full-asset properties: `109,400` stars, `492` heroes, `5,251,456` bytes, `STRC` version `6`, flags `3` (`ReadOnly` + `HasCustomName`, not procedural), rotation `(290, 0, 23.33)` degrees, date `2026-12-24T00:00:00Z`, and `109,400` unique canonical source IDs. Sorting is brightest-first by apparent magnitude with stable source-order tie breaking; the builder writes no subset or debug files.

## Running tests and Release install check (source checkout / source archive)

The unit tests below live under `tests/Python.Tests/` and `tests/data/` and run in a **source checkout or extracted source archive**, not inside the binary-only ZIP.

Python unit tests (Git Bash from source root):

```bash
PYTHONPATH=tools python -m unittest discover -s tests/Python.Tests -p test_*.py
```

CMake Debug / Release builds and tests (with `CMAKE` and `CTEST` set per root `README.md` or on `PATH`):

```bash
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

Release install (installs `bin/` executables, `lib/` static libs and CMake config, `include/`, all `assets/`, `docs/` guides/images, `examples/MinimalD3D11/` files, `tools/` Python CLIs and this README, package-specific `README.md` from `cmake/PackageREADME.md`, and `LICENSE`/`DATA_LICENSE.txt`/`THIRD_PARTY_NOTICES.md`/`CHANGELOG.md` into the chosen prefix):

```bash
cmake --install build/windows-msvc --config Release --prefix path/to/install-prefix
```

To reproduce the deterministic release binary/source ZIPs and their `.sha256` sidecars locally from a source checkout (requires a completed Release CMake build; script lives in `tools/build_release_package.py` in source only and is excluded from the binary ZIP):

```bash
python tools/build_release_package.py --cmake path/to/cmake.exe --build-dir build/windows-msvc --out-dir build/release
```

## Data attribution and licensing

`assets/catalogs/RealSky.bin` is derived from the **HYG Database v42** (`hyg_v42.csv`) by **Astronexus** and includes data associated with the **ESA Hipparcos** mission.

- Data copyright: Astronexus (HYG Database).
- Data license: Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0) — <https://creativecommons.org/licenses/by-sa/4.0/>. HYG source: <https://github.com/astronexus/HYG-Database>.
- Attribution and ShareAlike obligations apply to distributed HYG-derived real-sky catalogs. TheStars code is licensed separately under the MIT License (`LICENSE`).
- Full notices: [DATA_LICENSE.txt](../DATA_LICENSE.txt) and [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## Expanded HYG + Tycho-2 catalog package

In addition to HYG-only `assets/catalogs/RealSky.bin` (109,400 stars, CC BY-SA 4.0), this repository packages the expanded HYG v42 + non-Hipparcos Tycho-2 dataset and two nested catalogs:

| File | Stars | Heroes | Size (bytes) | Header metadata |
|---|---:|---:|---:|---|
| `assets/catalogs/hyg_v42_tycho2_250k.bin` | 250,000 | 492 | 12,000,256 | v6, flags `3` (`ReadOnly`+`HasCustomName`, non-procedural), name `HYG v42 + Tycho-2 Brightest 250k` |
| `assets/catalogs/hyg_v42_tycho2_400k.bin` | 400,000 | 492 | 19,200,256 | v6, flags `3`, name `HYG v42 + Tycho-2 Brightest 400k` |

Both expanded binaries use generation seed `42`, zero generation params, deterministic date `2026-12-24T00:00:00Z`, and rotation `(0, 0, 0)` (matching the source expanded binaries' rotation). `tools/build_expanded_sky.py` slices nested row prefixes (first 250,000 and first 400,000 data rows of the expanded CSV) and passes each through C12 `convert_hyg_catalog`, which sorts each slice brightest-first by apparent visual magnitude (`apparent_magnitude` ascending). Consequently:

- Generated record order differs from the source binaries (which list HYG rows then Tycho rows), so record order is not byte-identical, but **record multisets (48-byte records independent of order), counts, and 492 hero counts match the source binaries exactly**.
- The 250,000-row set is nested inside the 400,000-row set.
- Decoded canonical source IDs are all unique (zero-HIP/Tycho rows map to deterministic bit-63 ordinal IDs on decode).

Source data and notices packaged alongside:

- `assets/data/hyg_v42_tycho2_400k.csv.gz` — deterministic gzip (`mtime=0`, no filename in gzip header) of the source 400,000-row expanded CSV (40,310,554 bytes; decompressed bytes equal the source CSV byte-for-byte). Retains full HYG columns plus `source`, `tyc` (`TYC a-b-c`), `BTmag`, and `VTmag`. Tycho-only rows store `hip=''`, empty `dist` and `spect`, which the legacy binary format writes as HIP=0, distance 0 (unknown), and spectral type 255 (`Unknown`).
- `assets/data/hyg_v42_tycho2_NOTICE.txt` and `assets/data/Tycho2_ReadMe.txt` — verbatim byte-identical copies of the source notices.

### Expanded commands (runnable from repository root)

Validate both committed expanded binaries (writes no output files):

```bash
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_250k.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_400k.bin
```

Limited brightest-5,000 conversion directly from packaged `.csv.gz` (transparent gzip reader in `hyg_csv.py`), followed by validation:

```bash
python tools/convert_hyg.py --input assets/data/hyg_v42_tycho2_400k.csv.gz --output build/doc_expanded_limit5000.bin --limit 5000
python tools/validate_catalog.py build/doc_expanded_limit5000.bin
```

Clean the temporary expanded test output:

```bash
rm -f build/doc_expanded_limit5000.bin
```

Regenerate both committed expanded binaries from the packaged `.csv.gz` through C12 (deterministic bytes):

```bash
python tools/build_expanded_sky.py --input assets/data/hyg_v42_tycho2_400k.csv.gz --output-dir assets/catalogs --overwrite
```

`tools/build_expanded_sky.py` options: `-i/--input` (`.csv` or `.csv.gz`), `-o/--output-dir` (alias `--output`), `--limit` (input data-row pool cap; `0` default builds standard 250k/400k slices), `--overwrite`. Without `--overwrite`, existing target binaries block the build before either target is written.

To regenerate the deterministic gzip package from an explicit uncompressed source CSV via checked tooling (Git Bash, from repository root):

```bash
PYTHONPATH=tools python -c "import sys; from build_expanded_sky import package_expanded_gzip; print(package_expanded_gzip(sys.argv[1], 'assets/data/hyg_v42_tycho2_400k.csv.gz', overwrite=True))" path/to/hyg_v42_tycho2_400k.csv
```

### Expanded licensing (noncommercial restriction)

Expanded `hyg_v42_tycho2_*` files and `hyg_v42_tycho2_400k.csv.gz` combine **HYG v42 (CC BY-SA 4.0, Astronexus)** with **Tycho-2 (CC BY-NC 3.0 IGO, Hog et al. 2000, CDS VizieR I/259/tyc2)**. They are **not CC BY-SA-only**: Tycho-2-derived rows carry the **CC BY-NC 3.0 IGO NonCommercial restriction**. Packages/install trees that include expanded assets contain noncommercial-licensed data; distribute and use them only under both CC BY-SA 4.0 and CC BY-NC 3.0 IGO terms with all notices retained (`DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, `assets/data/hyg_v42_tycho2_NOTICE.txt`, `assets/data/Tycho2_ReadMe.txt`). HYG-only `assets/catalogs/RealSky.bin` remains CC BY-SA 4.0 without Tycho-2 noncommercial terms.

### Scheduled downstream verification for expanded catalogs

- **Expanded render verification (C22 external consumer acceptance)**: `TheStarsMinimalD3D11` and renderer acceptance checks load and render both `assets/catalogs/hyg_v42_tycho2_250k.bin` and `assets/catalogs/hyg_v42_tycho2_400k.bin` in addition to `RealSky.bin` (see [CATALOGS.md](../docs/CATALOGS.md) and [VALIDATION.md](../docs/VALIDATION.md)).
- **M11 (performance / benchmark coverage, C38)**: measured benchmarks must include `assets/catalogs/hyg_v42_tycho2_400k.bin` (400,000 stars) at 1080p and 4K with reference hardware/timing reports alongside other catalog sizes.

## Native GPU benchmark CLI (`TheStarsBenchmark`)

`TheStarsBenchmark` (`tools/benchmark/main.cpp`, `tools/benchmark/benchmark_io.cpp`, CMake target `TheStarsBenchmark`, installed to `bin/`) runs deterministic procedural + bundled 400k GPU benchmark matrices with nonblocking D3D11 timing deduplicated by `GpuTimingsFrameSequence` and bounded offscreen `D3D11_QUERY_EVENT` synchronization. See root `README.md` section **GPU Timing Benchmarks (`TheStarsBenchmark`)** for full flags, defaults, exit codes, report schemas, and measurement/synchronization definitions.

Quick commands from repository root after Release build:

```bash
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --output-dir build/benchmarks/smoke --overwrite
./build/windows-msvc/Release/TheStarsBenchmark.exe --full --driver hardware --output-dir build/benchmarks --overwrite
```
