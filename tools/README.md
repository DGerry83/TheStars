# TheStars Catalog Tools

Standard-library Python 3.11+ tools for converting HYG v42 CSV into checked `STRC` catalogs and validating catalog files. No third-party packages, network downloads, or fixed input paths are used by the tools. Run commands from the repository root (use `PYTHONPATH=tools` when importing `thestars` modules directly from Python).

## Scripts

- `tools/convert_hyg.py` — converts one explicit HYG CSV input to one `STRC` v6 real-sky catalog (`ReadOnly` flag set, `IsProcedural` flag clear, `HasCustomName` set when a non-empty display name is supplied, generation seed `42`, zero legacy generation params, rotation `(0, 0, 0)` and empty date unless set through the Python API).
- `tools/validate_catalog.py` — validates one explicit `STRC` v4/v5/v6 file (binary header/record checks plus origin-qualified source-ID uniqueness). Prints `Validation passed: {path} ({count} stars).` on success (exit `0`) and `Validation failed: {path}: {error}` on stderr on failure (exit `1`). Usage errors exit `2`.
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

Local developer example with an explicit local HYG v42 CSV path (limited brightest 10,000 stars; substitute your own HYG CSV path on other machines):

```bash
python tools/convert_hyg.py --input C:/Users/Matt/source/repos/CinematicShaders/HipparcosData/hyg_v42csv/hyg_v42.csv --output build/doc_real_limit10000.bin --limit 10000
python tools/validate_catalog.py build/doc_real_limit10000.bin
```

Remove temporary outputs after checking:

```bash
rm -f build/doc_synthetic_limit2.bin build/doc_real_limit10000.bin
```

## Building the bundled RealSky asset

Rebuild `assets/catalogs/RealSky.bin` from an explicit local HYG v42 CSV (pass `--overwrite` to replace an existing asset):

Generic form:

```bash
python tools/build_real_sky.py --input path/to/hyg_v42.csv --output assets/catalogs/RealSky.bin --overwrite
```

Local developer literal command:

```bash
python tools/build_real_sky.py --input C:/Users/Matt/source/repos/CinematicShaders/HipparcosData/hyg_v42csv/hyg_v42.csv --output assets/catalogs/RealSky.bin --overwrite
```

Validate the generated asset:

```bash
python tools/validate_catalog.py assets/catalogs/RealSky.bin
```

Expected full-asset properties: `109,400` stars, `492` heroes, `5,251,456` bytes, `STRC` version `6`, flags `3` (`ReadOnly` + `HasCustomName`, not procedural), rotation `(290, 0, 23.33)` degrees, date `2026-12-24T00:00:00Z`, and `109,400` unique canonical source IDs. Sorting is brightest-first by apparent magnitude with stable source-order tie breaking; the builder writes no subset or debug files.

## Running tests and Release install check

Python unit tests (Git Bash from repository root):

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

Release install (installs `assets/catalogs/RealSky.bin` plus `DATA_LICENSE.txt` and `THIRD_PARTY_NOTICES.md` into the chosen prefix):

```bash
cmake --install build/windows-msvc --config Release --prefix path/to/install-prefix
```

## Data attribution and licensing

`assets/catalogs/RealSky.bin` is derived from the **HYG Database v42** (`hyg_v42.csv`) by **Astronexus** and includes data associated with the **ESA Hipparcos** mission.

- Data copyright: Astronexus (HYG Database).
- Data license: Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0) — <https://creativecommons.org/licenses/by-sa/4.0/>. HYG source: <https://github.com/astronexus/HYG-Database>.
- Attribution and ShareAlike obligations apply to distributed HYG-derived real-sky catalogs. TheStars code is licensed separately under the MIT License (`LICENSE`).
- Full notices: [DATA_LICENSE.txt](../DATA_LICENSE.txt) and [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).
