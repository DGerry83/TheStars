# TheStars Catalog Tools

Standard-library Python 3.11+ tools for converting HYG v42 CSV into checked `STRC` catalogs and validating catalog files. No third-party packages, network downloads, or fixed input paths are used by the tools. Run commands from the repository root (use `PYTHONPATH=tools` when importing `thestars` modules directly from Python).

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

- **C22 (render verification / external consumer acceptance)**: must load and render both `assets/catalogs/hyg_v42_tycho2_250k.bin` and `assets/catalogs/hyg_v42_tycho2_400k.bin` in addition to `RealSky.bin` (recorded in `.flybywire/active/2026-12-24_TheStars_Implementation/EXPANDED_SKY_SCHEDULE.md` for parent application to `CHUNK_MAP.md` and future `CHUNK_C22_CONTRACT.md`).
- **M11 (performance / benchmark coverage, C38)**: measured benchmarks must include `assets/catalogs/hyg_v42_tycho2_400k.bin` (400,000 stars) at 1080p and 4K with reference hardware/timing reports alongside other catalog sizes.
