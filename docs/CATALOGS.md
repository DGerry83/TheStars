# Catalogs, Binary Format, Tools, Recipes, and Data Licensing

This guide covers the `STRC` binary catalog format (versions v4–v6, writer export v6), Python conversion/validation/build CLIs, native procedural generator CLI (`TheStarsGenerate`), bundled catalogs and expanded HYG + Tycho-2 assets, procedural JSON recipes, determinism guarantees, and data licensing.

Related guides: [INTEGRATION.md](INTEGRATION.md), [GENERATOR.md](GENERATOR.md), [VALIDATION.md](VALIDATION.md), [tools/README.md](../tools/README.md), [DATA_LICENSE.txt](../DATA_LICENSE.txt), [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## 1. `STRC` Binary Format (v4–v6; Export v6)

Constants are defined identically in C++ (`src/Infrastructure/Catalog/StrcConstants.h:21-65`) and Python (`tools/thestars/catalog_format.py` top-level constants):

- `Magic = 0x53545243` (`"STRC"` little-endian ASCII `53 54 52 43`), stored as little-endian `uint32` at byte offset `0`.
- `HeaderSize = 256` bytes; `RecordSize = 48` bytes per star; total file size is exactly `256 + starCount * 48` bytes.
  - Short files (`< 256` header bytes or `< expectedSize`) and trailing extra bytes (`> expectedSize`) are rejected (`MalformedCatalog` field `file_size`).
  - Minimum supported version `4`, maximum supported `6` (`MinVersion = 4`, `MaxVersion = 6`); **all C++ and Python saves/writes emit `STRC` version `6`** (`ExportVersion = 6`). v4 and v5 files are load/validation inputs only, never written.
- Endianness and types: all integers and IEEE-754 `float32` values are little-endian; C++ reads via explicit byte assembly (`StrcConstants.h` `ReadU16`/`ReadU32`/`ReadI32`/`ReadF32`), Python uses `struct` format `"<IHHiii"` header prefix and `"<ifiiffffffff"` record format.

### 1.1 Header layout (256 bytes)

| Byte offset | Size (bytes) | Field | v4 vs v5/v6 behavior |
|---:|---:|---|---|
| 0 | 4 | `magic` (`0x53545243` u32) | Same in v4, v5, v6 |
| 4 | 2 | `version` (u16) | `4`, `5`, or `6` on read; always `6` written |
| 6 | 2 | `headerFlags` (u16 bitmask) | v4/v5 allowed mask `0x3` (`ReadOnly` bit 0 + `HasCustomName` bit 1); v6 allowed mask `0x7` (adds `IsProcedural` bit 2). Bits above version mask rejected (`Header flags exceed version mask`) |
| 8 | 4 | `starCount` (i32, `>= 0`) | Negative rejected |
| 12 | 4 | `heroCount` (i32, `>= 0`) | Must equal exact count of records with `hero` flag bit 0 set (`Header hero count does not match hero-flagged records`) |
| 16 | 4 | `generationSeed` (i32) | Arbitrary int32 seed metadata; real-sky Python conversion uses `42`; C++ procedural generator uses recipe seed |
| 20 | 32 | `genParams[8]` (8 x f32) | All 8 must be finite; order in `CatalogMetadata.h`: `[0]` min magnitude, `[1]` max magnitude, `[2]` magnitude bias, `[3]` clustering, `[4]` population bias, `[5]` main-sequence strength, `[6]` red-giant frequency, `[7]` disc flatness |
| 52 | 12 | **v5/v6 only**: `rotation` (3 x f32 degrees X, Y, Z) | Present in v5/v6 at offsets 52, 56, 60; must be finite and each in `[0, 360]` degrees (`Rotation components must be within [0, 360] degrees`). **Not present in v4**: v4 reader defaults rotation to `(0, 0, 0)` and `display_name` starts at offset `52` instead |
| 52 (v4) / 64 (v5/v6) | 64 | `displayName` NUL-padded UTF-8 field (`DisplayNameFieldSize = 64`, max `63` non-NUL UTF-8 bytes) | Valid UTF-8 required (strict shortest-form scalar check rejecting surrogates/overlong sequences, `IsValidUtf8`); bytes before first NUL decoded. In v4 this field starts at byte 52 |
| 116 (v4) / 128 (v5/v6) | 32 | `createdUtc` date string NUL-padded ASCII/UTF-8 field (`DateFieldSize = 32`, max `31` non-NUL bytes) | Follows `displayName` immediately (`nameOffset + 64`). Reader decodes UTF-8 string as-is (empty string when unset; builders use ISO-8601 `"2026-12-24T00:00:00Z"`). Followed by zero padding to byte 256 |

Note offsets: in v5/v6 `rotation` occupies bytes `52..63`, `displayName` bytes `64..127`, `date` bytes `128..159`, and bytes `160..255` remain reserved zero padding. In v4 `displayName` occupies `52..115` and `date` `116..147`, with zero padding through byte 255. Writers zero-initialize the entire `256`-byte header vector before filling fields.

Header flag bits (`StrcConstants.h:28-32`):
- Bit 0 (`value 1`): `ReadOnly` — maps to `CatalogMetadata::ReadOnly` on load/save.
- Bit 1 (`value 2`): `HasCustomName` — maps to `CatalogMetadata::HasCustomName`. `StrcWriter` sets it strictly from `metadata.HasCustomName` (independent of whether `displayName` string is empty — a caller setting custom flag manually with empty name can produce flag `2` with empty name if validator allows; `StrcCatalogRepository` runs `CatalogValidator` on save so validator rules apply).
- Bit 2 (`value 4`, v6 only): `IsProcedural` — `StrcWriter` sets it iff `metadata.Origin == CatalogOrigin::Procedural`.

### 1.2 Record layout (48 bytes per star)

Each star record is exactly `48` bytes (`StrcConstants.h:47-60` offsets; Python `RECORD_FORMAT = "<ifiiffffffff"` with `i` used for both signed `spectral` and raw 32-bit `flags` bit pattern):

| Offset within record | Bytes | Type | Field / C++ `StarRecord` mapping | Validation on decode/load |
|---:|---:|---|---|---|
| 0 | 4 | i32 | `hip` (legacy int32 Hipparcos / zero-HIP marker on disk) | Converted via `SourceRecordId::FromLegacy(origin, hip, index)` — see §1.4 |
| 4 | 4 | f32 | `distance` | `0.0F` decodes to `std::nullopt` (unknown distance); non-zero must be finite and `> 0.0F` pc (`Present distance must be greater than 0 pc`); negative distance rejected |
| 8 | 4 | i32 | `spectral` (spectral enum raw value) | Allowed `0..7` or `255` (`Unknown` = `255`): `Spectral type must be 0..7 or 255` |
| 12 | 4 | u32 | `flags` (star flags bitmask) | Only bit 0 (`StarFlagHeroBit = 1`, hero) allowed (`Star flags contain unknown bits beyond bit 0`) |
| 16 | 4 | f32 | `dirX` | Finite; unit vector check with dirY/dirZ below |
| 20 | 4 | f32 | `dirY` | Finite; unit vector check |
| 24 | 4 | f32 | `dirZ` | Finite; unit Euclidean length `|len - 1| <= 1e-4` (`Direction must have unit Euclidean length within 1e-4`) |
| 28 | 4 | f32 | `apparentMagnitude` | Finite (`ValidateStarValues` requires `std::isfinite`; lower values are brighter). Canonical `CatalogValidator` also checks finiteness |
| 32 | 4 | f32 | `colorR` | Finite and `>= 0.0` (`Color components must be >= 0`) |
| 36 | 4 | f32 | `colorG` | Finite and `>= 0.0` |
| 40 | 4 | f32 | `colorB` | Finite and `>= 0.0` |
| 44 | 4 | f32 | `temperatureK` | Finite and `> 0.0` K (`Temperature must be greater than 0 K`) |

Field prefix in errors is `stars[<index>].<member>` (e.g. `stars[0].direction`) with `ErrorCode::MalformedCatalog` (`code = 8`) on load.

### 1.3 `CatalogMetadata` round-trip mapping

| `CatalogMetadata` field | STRC persistence behavior |
|---|---|
| `DisplayName` | Header 64-byte UTF-8 field (truncation rejected — max 63 bytes encoded by writer; `DisplayNameMaxBytes = 63`) |
| `ReadOnly` | Header flag bit 0 |
| `HasCustomName` | Header flag bit 1 |
| `HeroCount` | Header `heroCount` int32 — `StrcWriter` computes header value from the actual count of `star.IsHero()` flagged records (`StrcWriter.cpp:26-32`); on decode reader verifies header `heroCount` equals flagged count and sets `metadata.HeroCount` to it. Callers should keep `metadata.HeroCount` equal to flagged count for `CatalogValidator` consistency |
| `Rotation` | v5/v6 header bytes 52–63; saved into v6 header on save; `[0, 360]` degrees validated by `CatalogValidator` |
| `CreatedUtc` | Header 32-byte date field (UTF-8 string stored verbatim, max 31 bytes; format convention `YYYY-MM-DDTHH:MM:SSZ` ISO-8601 UTC — `CatalogMetadata.h` comment states convention; STRC codec validates UTF-8 field, not date grammar) |
| `Origin` | Derived on load solely from `IsProcedural` header flag: flag set -> `CatalogOrigin::Procedural` (`2`), flag clear -> `CatalogOrigin::Hyg` (`0`) (`StrcReader.cpp`). **Consequence**: in-memory `CatalogOrigin::Legacy` (`1`) or `CatalogOrigin::Synthetic` (`3`) saved to STRC is written with `IsProcedural` clear and reloads with `metadata.Origin = CatalogOrigin::Hyg` |
| `GenerationSeed` | Header `generationSeed` int32 (`metadata.GenerationSeed`) |
| `GenerationParams` (8 floats) | Header `genParams[0..7]` |
| `SourceName`, `SourceVersion`, `DataLicense` | **Not stored** in STRC binary header (`StrcReader` leaves them default empty strings); preserve externally if needed |
| `RecipeVersion` | Not stored in STRC: `StrcReader` passes `std::nullopt` on load. (In-memory `ProceduralCatalogGenerator` sets `RecipeVersion` to `recipe.AlgorithmVersion`, i.e. `1` — that field is lost to `std::nullopt` on STRC save/reload) |
| `CatalogId` (runtime `Id()`) | **Not stored in STRC** — see §1.5 |

For exact reproducibility of procedural generation, persist the **JSON recipe** (`schemaVersion`, `algorithmVersion`, all 22 `generation.*` settings — see §5) alongside STRC, as the generator's export `--includeRecipe` option and File menu recipe actions do. Also note 8 `genParams` names in `CatalogMetadata` comments are legacy header parameter slots; for HYG real-sky conversion `genParams` are all `0.0` and `generationSeed = 42` metadata only (HYG positions come from CSV, not procedural seed).

### 1.4 Star-record IDs (`SourceRecordId`) vs runtime `CatalogId`

`StarRecord::Id` is `SourceRecordId { CatalogOrigin Origin; uint64 Value; }` (`include/TheStars/Core/StarRecord.h`):

- **Nonzero legacy `hip`**: `Value = uint32(hip)` (exact 32-bit bit pattern, negative `hip` int32 maps to `0x80000000..0xFFFFFFFF`, e.g. `hip = -1` -> `0xFFFFFFFF`; never sign-extends). `ToLegacyHipparcos()` writes the same 32-bit pattern back to disk -> exact round-trip of nonzero `hip` `Value` across save and load regardless of record ordering.
- **Zero `hip` (`hip == 0`, HIP-less rows such as Tycho-2-only rows)**: writer writes `hip = 0` on disk (`ToLegacyHipparcos()` returns `0` for bit-63-synthesized IDs). Reader calls `FromLegacy(origin, 0, fileOrdinal)` which sets `Value = ZeroHipMarker | (fileOrdinal & (ZeroHipMarker - 1))` where `ZeroHipMarker = 1ULL << 63` and `fileOrdinal` is the **0-based record index in the file**.
  - Consequence 1: multiple HIP-less rows get **distinct** deterministic IDs (unless there are `>= 2^63` stars, impossible in format).
  - Consequence 2: because IDs depend on **file ordinal**, a zero-HIP row's ID value depends on its record position in the `.bin` file. `convert_hyg.py` synthesizes `SourceRecordId.from_legacy(Hyg, 0, csv_row_index)` from **CSV row index** and then **sorts by apparent magnitude** before writing — so a HIP-less row's Python pre-sort `source_id.value` (`bit63 | csv_row_index`) can differ from its post-decode C++/Python `id.value` (`bit63 | file_ordinal`) once written at a new sorted position. Once in the STRC file, subsequent STRC save/load round-trips preserve file order and therefore preserve `bit63 | file_ordinal` unchanged.
- **Uniqueness requirement**: `SourceRecordId` equality includes both `Origin` and `Value`. Canonical `CatalogValidator` rejects duplicate `(Origin, Value)` pairs on load/save (`"Duplicate origin-qualified source record ID"`, `src/Core/Catalog/CatalogValidator.cpp:110-114`); Python `validate_catalog.py` also rejects duplicate `(origin, value)` pairs with `duplicate source ID ... (origin ...)`. Consequently, a CSV with duplicate **nonzero** `hip` values maps to duplicate `SourceRecordId` values and fails validation (`validate_catalog.py` catches it explicitly; C++ `StrcCatalogRepository` catches it via `CatalogValidator`). `convert_hyg.py` Python `encode` itself only checks binary field validity (codec docstring notes codec does not reject duplicate disk HIPs — full canonical validation does). For bundled HYG/Tycho-2 catalogs, canonical source IDs are unique.
- **Procedural generator star IDs**: `ProceduralCatalogGenerator` assigns `SourceRecordId{CatalogOrigin::Procedural, recordId}` with sequential counter `nextRecordId` starting at `1` (`ProceduralCatalogGenerator.cpp:119`): hero records receive `1..HeroCount` during hero generation and regular records receive `HeroCount+1..Count` during regular generation. The generator then magnitude-sorts `heroes` and `regulars` separately (`MagnitudeThenIdLess` comparator — ascending magnitude with source-record-ID tie-break) and concatenates `heroes` followed by `regulars` into final `stars` (`ProceduralCatalogGenerator.cpp:215-233`). Because IDs are attached to the `StarRecord` objects and sorted with them, final record order is hero-first (each group magnitude-sorted), not ascending ID order. All `Value` fields are in `1..Count` (bit 63 clear, nonzero, `< 2^31` since `Count <= 500,000`) and `IsProcedural` metadata sets header flag `IsProcedural` so reload reconstructs identical `(Origin=Procedural, Value)` `SourceRecordId`s -> **procedural star-record `SourceRecordId`s round-trip exactly** through generator save/reload. (With `Count` up to 500,000, IDs are never zero.)

### 1.5 Runtime `CatalogId` on reload

`Catalog::Id()` is a session/runtime catalog identity (`{uint64 High, Low}`), not persisted in STRC:
- `StrcReader` constructs `Catalog(CatalogId{}, ...)` (`Id() == {0,0}`). Direct `StrcCatalogRepository::Load` therefore returns `CatalogId{0,0}` (which passes canonical `CatalogValidator` and can be passed straight to `D3D11Renderer::SetCatalog`).
- In the generator (and `CatalogLoader` use case), `CatalogLoader::Load` publishes through `CatalogPublisher::Publish` (`src/Application/Catalog/CatalogPublisher.cpp`): if `catalog.Id()` is `{0,0}`, `CatalogPublisher` mints a fresh nonzero runtime `CatalogId` via `CatalogIdentityFactory::CreateId()` (random-seeded bit-mixing counter, nonzero high/low). **Reloading a `.bin` from disk therefore mints a new runtime `CatalogId` on each fresh load**, while star records and `star.Id` values follow the rules above.
- In-session Save / Save As (`GeneratorPresenter::BuildSaveSnapshot` / `SaveCatalogToPath`) keeps `ActiveCatalog_->Id()` in the saved snapshot and re-publishes that nonzero ID in the current session without re-minting, while disk files never store it — a later process reload from that saved `.bin` gets a new runtime `CatalogId` and identical saved star records.

### 1.6 Atomic writes and overwrite protection

- **C++** `StrcCatalogRepository::Save` encodes to v6 bytes in memory first, then calls `WindowsFileSystem::WriteAtomic(path, bytes, overwrite)`: creates a unique same-directory `.tmp` file (`CREATE_NEW`), writes and `FlushFileBuffers`, checks `CloseHandle` (`CloseChecked`), then atomically `MoveFileExW` with `MOVEFILE_WRITE_THROUGH` (plus `MOVEFILE_REPLACE_EXISTING` iff `overwrite == true`). Without `overwrite`, existing files are never replaced; on failure, temporary files are closed and deleted and pre-existing targets remain byte-untouched. Output **parent directory must already exist** for `WriteAtomic` (`CreateFileW` on temp file in target directory fails if folder missing; `TheStarsGenerate` documents exit `1` when parent missing).
- **Python** `convert_hyg.py` `_write_bytes_atomic`: pre-checks parent directory is an existing directory and target is not an existing directory, rejects existing target without `--overwrite`, then writes to `tempfile.mkstemp` temp file in the same directory, flushes and `os.fsync`s, re-checks overwrite nonexistence just before `os.replace`, and unlinks `.tmp` on failure (`try/finally` cleanup).

## 2. Python Catalog Tools (Standard Library Only, Python 3.11+)

All tools in `tools/` use only the Python standard library — no third-party packages and no network downloads at tool runtime. Run from repository root (or set `PYTHONPATH=tools` when importing `thestars` modules directly). Both `.csv` and gzip-compressed `.csv.gz` inputs are accepted transparently (`hyg_csv.py` gzip reader; invalid gzip raises clean `invalid_gzip` error).

### 2.1 `tools/convert_hyg.py` — HYG CSV to STRC v6 real-sky converter

Exact syntax and help strings (`tools/convert_hyg.py:51-57, 91-102`):

```text
python tools/convert_hyg.py -i <input.csv[.gz]> -o <output.bin> [--name NAME] [--limit N] [--strict] [--overwrite]
```

| Option | Required | Default | Meaning (exact CLI help text in backticks below) |
|---|---|---|---|
| `-i`, `--input` | yes | — | `Input HYG v42 CSV path.` |
| `-o`, `--output` | yes | — | `Output catalog path.` (parent directory must already exist) |
| `--name` | no | `None` -> empty display name | `Catalog display name.` Sets `HasCustomName` header flag only when non-empty; max `63` UTF-8 bytes enforced by header field encoder. When omitted, header `displayName` is empty string and `HasCustomName` flag clear — pass `--name` if you want a display name in `CatalogMetadata` (generator catalog list and header show `Metadata.DisplayName`, so supply `--name` for named user-facing catalogs) |
| `--limit` | no | `0` | `Keep only the brightest N stars; 0 keeps all valid stars.` Must be non-negative integer (`0` or positive); negative or non-integer values are argparse usage errors (exit `2`) |
| `--strict` | no | `False` | `Fail on the first invalid input row.` Without it, invalid rows are skipped and recorded in `ConversionReport.diagnostics` |
| `--overwrite` | no | `False` | `Replace an existing output file.` Without it, existing target files are preserved and command fails with exit `1` |

Parser description string: `Convert an HYG v42 CSV file to a TheStars STRC catalog.`

**Row transformation and filtering rules** (`tools/thestars/hyg_csv.py:177-249`):
1. **Sol filter**: `proper == "Sol"` (case-sensitive trimmed value `"Sol"`) is domain-filtered out in **both** strict and lenient modes (`filtered_count` increments; not an error). `proper` non-empty (other than Sol) sets hero flag `FLAG_IS_HERO = 1` (`hyg_csv.py:237`); unnamed stars get flags `0`.
2. **Distance domain filter**: if `dist` parses to a finite float `>= 100000.0` pc (`MAX_DISTANCE_PC = 100000.0`), row is domain-filtered out in **both** modes (`filtered_count`). Missing or non-numeric `dist` is treated as unknown distance (not domain-filtered); negative `dist` is an invalid row (`negative_distance` error).
3. **Position and magnitude**: required float columns `x`, `y`, `z` and `mag` (missing column header raises `missing_columns` on file open). If all `|x|,|y|,|z| < POSITION_EPSILON` (`1e-4`), raises `zero_position` row error. `mag` must be a valid float. Distance rules: missing/NaN/inf `dist` -> `DistancePc = None` (unknown); negative -> invalid; `0.0` -> `None`; positive `< 100000` -> `DistancePc = dist`.
4. **Color and temperature**: from `ci` color index via `color_index_to_temp(ci)` and `blackbody_rgb(temperature)` (`tools/thestars/color.py` — Ballesteros color-index-to-temperature and Tanner Helland blackbody RGB helpers, tested in `tests/Python.Tests/test_color.py`). Spectral string `spect` mapped by `spectral_type_to_enum` (`tools/thestars/color.py:88-95`): trims whitespace, takes uppercase leading character, looks up `SPECTRAL_LETTER_MAP`, and returns `SpectralType.Unknown` (`255`) when empty or unmapped. `SpectralType` values (`include/TheStars/Core/StarRecord.h`): `O=0, B=1, A=2, F=3, G=4, K=5, M=6, L=7`, `Unknown=255`.
5. **Direction normalization and Y flip**: normalizes `(x, y, z)` to unit length then applies single Y negation `(dx, -dy, dz)` (`hyg_csv.py:223-224`) to convert HYG source handedness into the renderer's coordinate basis.
6. **HIP to source ID**: `hip` column integer parsed if within `INT32_MIN..INT32_MAX` else `0`; `source_id = SourceRecordId.from_legacy(CatalogOrigin.Hyg, legacy_hip, row.row_index)` (`row.row_index` is 0-based data-row index in input CSV). Nonzero HIP rows have `value = uint32(hip)`; HIP-less rows use `bit63 | row_index` pre-sort.

**Sorting, limiting, and metadata** (`tools/convert_hyg.py:235-258`):
- If `accepted_count == 0` (all rows filtered/rejected or empty CSV), fails with `No valid stars were found in {path}.` (`error.csvEmpty` text) and exit `1`.
- Sorts accepted stars by **ascending apparent magnitude** (`sorted(result.stars, key=lambda star: star.apparent_magnitude)` — Python `sorted` is stable so equal magnitudes keep source input order = brightest-first with stable source-order tie-breaking), then slices first `limit` rows when `limit > 0` (`limit` slices after sorting, so `--limit N` keeps brightest N).
- Header metadata written: `version = 6`; `header_flags = ReadOnly (1)` always + `HasCustomName (2)` if non-empty `display_name` (`IsProcedural` bit `4` always clear); `generationSeed = 42` (`GENERATION_SEED = 42`); `genParams = (0.0,) * 8`; `rotation` default `(0.0, 0.0, 0.0)` and `date` default `""` on CLI (Python API `convert_hyg_catalog(..., rotation=..., date=...)` allows overriding both — used by `build_real_sky.py`).

**Stdout, stderr, and exit codes**:
- Success: exit `0`, prints two lines to stdout via `format_conversion_report` (`reports.py`):
  ```text
  Converted <accepted> stars; skipped <filtered + rejected> rows.
  Wrote <output_path> (<written_count> stars).
  ```
  Note `skipped` in the summary string is `filtered_count + rejected_count` (`format_conversion_report` passes `report.filtered_count + report.rejected_count`), so filtered domain rows (Sol and far-distance rows) are included in the printed "skipped" number, while `<accepted>` is pre-limit accepted count and `<written_count>` is after `--limit`.
- Runtime/conversion failure: exit `1`, prints the single error message line to stderr (e.g. `Output exists: {path}. Use --overwrite to replace it.`, `CSV row {line}: {field}: {error}` or `CSV row {line}: {error}`, `No valid stars were found in {path}.`, `Output parent directory does not exist or is not a directory: {parent}`, `Invalid catalog metadata or record values: {detail}`). Temporary `.tmp` files are removed on failure.
- Argparse usage errors (missing `-i`/`-o`, unknown flag, negative `--limit`): exit `2` on stderr. `--help` prints full parser help to **stdout** and exits `0` (standard `argparse`, verified raw).

### 2.2 `tools/validate_catalog.py` — STRC v4/v5/v6 validator

Exact syntax (`tools/validate_catalog.py:17-42`):

```text
python tools/validate_catalog.py <input.bin>
```

- Single positional argument `input` (`Input catalog path.`). Parser description: `Validate a TheStars or legacy STRC catalog.`
- Validates binary header/record decode via `thestars.catalog_format.decode` (supports versions `4, 5, 6`, UTF-8 strings, header flags mask per version, sizes, unit directions within tolerance, finite floats, positive temperature, non-negative colors, flags mask, `heroCount` match, `genParams` finite) **plus origin-qualified `source_id` uniqueness** (`validate_catalog.py:22-32`, raising `duplicate_source_id` on `(origin, value)` duplicates). Note Python `decode` checks binary format values; Python `validate_catalog_file` adds the cross-record source-ID uniqueness check (`decode` itself does not reject duplicate nonzero disk HIPs).
- Success: exit `0`, stdout exact `Validation passed: {path} ({count} stars).\n` (`path` is the exact CLI string argument).
- Failure: exit `1`, stderr exact `Validation failed: {path}: {error}\n` where `{error}` is `{field}: {message}` when field set (e.g. `version: unsupported STRC version 3`, `file_size: file shorter than 256-byte header` / `size <len> < expected <n>`, `stars[0].source_id: duplicate source ID ...`) or OS error string on read failure.
- Usage errors (missing or extra positional arguments, unknown options): `argparse` prints usage/error to stderr and exits `2`. `--help` is standard Python `argparse` help action: prints full help to **stdout** and exits `0` (verified raw exit code in C40 run).

Runnable verification from repository root (writes only into `build/` and cleans up after):

```bash
python tools/validate_catalog.py assets/catalogs/RealSky.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_250k.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_400k.bin

python tools/convert_hyg.py --input tests/data/synthetic_stars.csv --output build/doc_synthetic_limit2.bin --limit 2
python tools/validate_catalog.py build/doc_synthetic_limit2.bin
rm -f build/doc_synthetic_limit2.bin

python tools/convert_hyg.py --input assets/data/hyg_v42_tycho2_400k.csv.gz --output build/doc_expanded_limit5000.bin --limit 5000
python tools/validate_catalog.py build/doc_expanded_limit5000.bin
rm -f build/doc_expanded_limit5000.bin
```

`tools/convert_hyg.py` also exposes reusable Python API `convert_hyg_catalog(input_path, output_path, display_name=None, limit=0, strict=False, overwrite=False, rotation=(0.0, 0.0, 0.0), date="")` returning `ConversionReport` (fields `input_path`, `output_path`, `total_count`, `accepted_count`, `filtered_count`, `rejected_count`, `written_count`, `hero_count`, `limit`, `bytes_written`, `diagnostics`).

### 2.3 `tools/build_real_sky.py` — approved `RealSky.bin` builder

Builds `RealSky.bin` via `convert_hyg_catalog` with fixed approved metadata (`tools/build_real_sky.py`):

- Display name `HYG v42 Full Catalog (Real Sky)`, rotation `(290.0, 0.0, 23.33)` degrees, deterministic date `2026-12-24T00:00:00Z`, `ReadOnly` set, `HasCustomName` set (via non-empty name), `IsProcedural` clear, `generationSeed = 42`, `genParams` all `0.0`.
- Flags: `-i`/`--input` (required HYG CSV path), `-o`/`--output` (required output path), `--overwrite` (store_true). No `--name`/`--limit` flags (metadata fixed by builder).
- Expected full-asset properties (`tools/README.md:128`, verified by asset tests): `109,400` stars, `492` heroes, file size `256 + 109400*48 = 5,251,456` bytes, `STRC` v6 flags `3`, rotation `(290, 0, 23.33)`, date `2026-12-24T00:00:00Z`, `109,400` unique origin-qualified source IDs. Never patches binary bytes directly — writes only through `convert_hyg_catalog` atomic codec.

Rebuild command (requires local HYG v42 CSV — input is not bundled raw uncompressed):

```bash
python tools/build_real_sky.py --input path/to/hyg_v42.csv --output assets/catalogs/RealSky.bin --overwrite
python tools/validate_catalog.py assets/catalogs/RealSky.bin
```

### 2.4 `tools/build_expanded_sky.py` — nested HYG + Tycho-2 250k/400k builder and gzip packaging

Builds nested `hyg_v42_tycho2_250k.bin` and `hyg_v42_tycho2_400k.bin` from an explicit expanded CSV or `.csv.gz` (`tools/build_expanded_sky.py`).

Syntax and options:

```text
python tools/build_expanded_sky.py -i <expanded.csv[.gz]> -o <output_dir> [--limit N] [--overwrite]
```

- `-i`/`--input`: required expanded HYG v42 + Tycho-2 CSV or `.csv.gz` path.
- `-o`/`--output-dir` (alias `--output`): required output directory path (the builder creates `out_dir` automatically with `out_dir.mkdir(parents=True, exist_ok=True)` — unlike `convert_hyg.py`, which requires the output parent directory to already exist).
- `--limit` (default `0`): non-negative input data-row **pool cap**. `max_pool = min(400000, limit)` when `limit > 0` else `400000`; reads up to `max_pool + 1` rows to detect overflow (`has_more_rows`). Target slices take first `250000` and first `400000` data rows of the buffered input pool (`slice_rows = pool_rows[:target_size]` — when input pool has fewer rows than target, slice length is shorter pool length; `convert_hyg_catalog` then sorts that slice brightest-first by magnitude and writes it with `limit=0`).
- `--overwrite`: pre-checks **both** output target paths **before** reading or writing any output — if either exists and `--overwrite` is omitted, fails with `output_exists` and leaves both files untouched (`build_expanded_sky.py:171-180`).
- Output target filenames and fixed display names:
  - `hyg_v42_tycho2_250k.bin` -> display name `HYG v42 + Tycho-2 Brightest 250k`
  - `hyg_v42_tycho2_400k.bin` -> display name `HYG v42 + Tycho-2 Brightest 400k`
  - Both call `convert_hyg_catalog` with `limit=0`, `strict=False`, `rotation=ROTATION` (`(0.0, 0.0, 0.0)`), and `date=DATE` (`"2026-12-24T00:00:00Z"`) (`build_expanded_sky.py:32-33,225-235`); `convert_hyg_catalog` sets `ReadOnly` flag `1` plus `HasCustomName` flag `2` (total flags `3`, `IsProcedural` clear), `generationSeed = 42`, `genParams` all `0.0`. The builder creates `out_dir` itself via `out_dir.mkdir(parents=True, exist_ok=True)`.

**Pool and `--limit` semantics**: `max_pool = min(400000, limit)` when `limit > 0` else `400000`. Builder reads up to `max_pool + 1` non-empty CSV data rows via `itertools.islice` and records `has_more_rows` if more than `max_pool` rows were read; `pool_rows` keeps at most `max_pool` rows (padding/truncating each row list to header length). For each target size `target_size` in `{250000, 400000}`, `slice_rows = pool_rows[:target_size]` (no explicit raise on short input — when the pool has fewer than `target_size` rows, the slice simply contains all `len(pool_rows)` available rows, and `convert_hyg_catalog` writes that many stars). When the slice covers the whole input pool (`limit == 0 and not has_more_rows and len(slice_rows) == len(pool_rows)`), builder passes `src` directly to `convert_hyg_catalog`; otherwise it writes a temporary slice CSV in a temp directory (`tempfile.TemporaryDirectory()` cleaned on exit). Result `written_count` equals the actual number of accepted stars written (after domain filtering inside `convert_hyg_catalog`) — so with a short custom input, both output files can contain the same smaller star count.

**Gzip packaging**: `package_expanded_gzip` and `gzip_compress_deterministic` produce deterministic `.csv.gz` with `mtime=0` and no embedded original filename in gzip header; packaged `assets/data/hyg_v42_tycho2_400k.csv.gz` is `40,310,554` bytes and decompresses byte-for-byte to the source 400,000-row expanded CSV (400,000 data rows — exact). Retains full HYG columns plus `source`, `tyc` (`TYC a-b-c`), `BTmag`, `VTmag`. Tycho-only rows store empty `hip`, empty `dist`, and empty `spect`, which convert to `hip = 0` (synthesized bit-63 ordinal `source_id`), unknown distance (`None` -> STRC `0.0`), and `spectral = 255` (`Unknown`).

Regenerate committed expanded binaries and packaged gzip from an explicit source CSV:

```bash
# Regenerate both committed .bin files deterministically from packaged .csv.gz:
python tools/build_expanded_sky.py --input assets/data/hyg_v42_tycho2_400k.csv.gz --output-dir assets/catalogs --overwrite

# Repackage deterministic gzip from uncompressed expanded CSV:
PYTHONPATH=tools python -c "import sys; from build_expanded_sky import package_expanded_gzip; print(package_expanded_gzip(sys.argv[1], 'assets/data/hyg_v42_tycho2_400k.csv.gz', overwrite=True))" path/to/hyg_v42_tycho2_400k.csv
```

## 3. Bundled and Expanded Catalog Assets

| File | Stars | Heroes | File size (bytes) | STRC header / metadata | Data license |
|---|---:|---:|---:|---|---|
| `assets/catalogs/RealSky.bin` | `109,400` | `492` | `5,251,456` | v6, flags `3` (`ReadOnly`+`HasCustomName`), name `HYG v42 Full Catalog (Real Sky)`, rotation `(290, 0, 23.33)`, date `2026-12-24T00:00:00Z` | HYG **CC BY-SA 4.0** only (no Tycho-2 rows, no NonCommercial restriction) |
| `assets/catalogs/hyg_v42_tycho2_250k.bin` | `250,000` | `492` | `12,000,256` | v6, flags `3`, name `HYG v42 + Tycho-2 Brightest 250k` (rotation `(0,0,0)`) | HYG **CC BY-SA 4.0** + Tycho-2 **CC BY-NC 3.0 IGO** (NonCommercial) |
| `assets/catalogs/hyg_v42_tycho2_400k.bin` | `400,000` | `492` | `19,200,256` | v6, flags `3`, name `HYG v42 + Tycho-2 Brightest 400k` (rotation `(0,0,0)`) | HYG **CC BY-SA 4.0** + Tycho-2 **CC BY-NC 3.0 IGO** (NonCommercial) |
| `assets/data/hyg_v42_tycho2_400k.csv.gz` | `400,000` CSV data rows (`109,400` HYG + `290,600` non-HIP Tycho-2 rows per test assertions) | n/a (CSV) | `40,310,554` | deterministic gzip `mtime=0`, no filename field | Same combined HYG + Tycho-2 terms |

Expanded binary and CSV notes (verified by `tests/Python.Tests/test_build_expanded_sky.py` and `tools/README.md:171-180`):
- The 250,000-row set is a **nested prefix** of the 400,000-row source CSV pool (`250,000` subset of `400,000`).
- Source expanded binaries (if obtained externally) listed HYG rows then Tycho rows; rebuilt TheStars `.bin` files pass each slice through `convert_hyg_catalog` which sorts **brightest-first by apparent visual magnitude** (`apparent_magnitude` ascending, stable ties). Therefore rebuilt binary **record order** is magnitude-sorted, while **record multisets** (48-byte record values) of bundled files match their approved counts/hero counts. Because record order is magnitude-sorted in bundled files, zero-HIP synthesized IDs (`bit63 | file_ordinal`) in the bundled `.bin` decode consistently by file position.
- Expanded CSV decompresses byte-identically to upstream expanded source CSV; `assets/data/hyg_v42_tycho2_NOTICE.txt` and `assets/data/Tycho2_ReadMe.txt` are verbatim byte-pinned upstream/source notices (SHA-256 pinned in `test_build_expanded_sky.py` — do not edit or reformat them).

Bundled generator default: `TheStarsGenerator` loads `assets/catalogs/RealSky.bin` by default on fresh install (109,400 stars, read-only, rotation `(290, 0, 23.33)`). It can also load the 250k/400k expanded `.bin` files via **Load Catalog...** or by placing them in the catalog browse folder — generator does not restrict `.bin` loading to `RealSky.bin`, but bundled `RealSky.bin` deletion is protected.

## 4. Native Procedural Generator CLI (`TheStarsGenerate`)

`TheStarsGenerate` (CMake target `TheStarsGenerate`, source `tools/generate_catalog.cpp`, installed to `<prefix>/bin/TheStarsGenerate.exe`) generates deterministic procedural `STRC` v6 catalogs from a complete JSON recipe and saves atomically via `StrcCatalogRepository` + `WindowsFileSystem::WriteAtomic`.

### 4.1 CLI syntax and exit codes

```text
TheStarsGenerate <recipe.json> <output.bin> [--overwrite]
```

| Condition | Exit code | Output |
|---|---|---|
| Success (`argc == 3`, or `argc == 4` with exact `--overwrite` as argv[3]) | `0` | stdout `Generated <count> stars to <output.bin>\n` (where `<output.bin>` is the exact argument string passed); stderr empty |
| Usage error (`argc` not 3 or 4, `argv[3]` not `--overwrite`, or empty `argv[1]`/`argv[2]`) | `2` | stderr `Usage: TheStarsGenerate <recipe.json> <output.bin> [--overwrite]\n` (note `--help` is an unknown argument -> usage error exit `2`) |
| Recipe load failure (missing file, read error, malformed JSON, unsupported schema/algorithm version, wrong types, missing/unknown keys, out-of-range values) | `1` | stderr `Recipe load failed [<field>]: <message>` or without field `Recipe load failed: <message>` |
| Output existence check failure | `1` | stderr `Output check failed ...` |
| Output already exists without `--overwrite` | `1` | stderr `Output file already exists (pass --overwrite to replace): <path>`; existing file left byte-untouched |
| Procedural generation failure (validation/cross-field rule failure, cancellation not applicable here — no cancel flag passed by CLI) | `1` | stderr `Catalog generation failed [<field>]: <message>` |
| Catalog save failure (missing parent folder — **parent directories are never created** — write/close/move failure) | `1` | stderr `Catalog save failed [<field>]: <message>` |

Runtime errors come from Core validator messages via `PrintFailure` (`tools/generate_catalog.cpp:15-25,28-91`); no window, COM apartment, D3D11 device, or `%APPDATA%` access occurs in `TheStarsGenerate`.

### 4.2 Recipe JSON schema and rules

Files: `assets/config/default.recipe.json` (default fixture, copied byte-identically at `tests/data/default.recipe.json`) and `assets/config/recipe.schema.json` (JSON Schema Draft 2020-12, `additionalProperties: false`).

- Root object: **exactly 3 keys**: `"schemaVersion"` (`1`), `"algorithmVersion"` (`1`), `"settings"` (object). Any missing or unknown root key -> `InvalidSettings` (or schema validation failure on load).
- `"settings"`: **all 22 `generation.*` descriptor IDs** required, **no missing and no unknown keys** (the exact 22 `Id` strings from `SettingDescriptor.cpp:146-167`: `generation.algorithmVersion`, `generation.seed`, `generation.count`, `generation.minMagnitude`, `generation.maxMagnitude`, `generation.heroCount`, `generation.mainSequenceStrength`, `generation.redGiantFrequency`, `generation.colorSaturation`, `generation.magnitudeBias`, `generation.populationBias`, `generation.clustering`, `generation.discFlatness`, `generation.discFalloff`, `generation.bandBoost`, `generation.bandSharpness`, `generation.bulgeIntensity`, `generation.bulgeWidth`, `generation.bulgeHeight`, `generation.bulgeSoftness`, `generation.bulgeNoiseScale`, `generation.bulgeNoiseStrength`).
- Integer settings (`algorithmVersion`, `seed`, `count`, `heroCount`) require JSON **integer** values (a JSON float `50.5` rejected; `50.0` behavior — `JsonRecipeRepository` checks `is_number_integer()` so write whole values as JSON integers). Float settings accept JSON integer or float values and must be finite.
- Only `schemaVersion == 1` and `algorithmVersion == 1` accepted (root `algorithmVersion` must also match `settings["generation.algorithmVersion"]`). Unsupported versions fail with `ErrorCode::UnsupportedVersion` (code `4`) rather than migrating or filling defaults.
- Canonical API value ranges (`GenerationSettingsValidator` against `SettingDescriptor` `Minimum`/`Maximum`):
  - `generation.algorithmVersion`: `1` (integer fixed)
  - `generation.seed`: `0` to `2147483647` (`int32` max; UI slider uses `0..99999`)
  - `generation.count`: `1` to `500,000` (UI slider uses `1000..100000`)
  - `generation.minMagnitude`: `-2.0` to `3.0`
  - `generation.maxMagnitude`: `5.0` to `12.0`
  - `generation.heroCount`: `16` to `1024`
  - `generation.mainSequenceStrength`: `0.0` to `1.0`
  - `generation.redGiantFrequency`: `0.0` to `1.0`
  - `generation.colorSaturation`: `0.5` to `4.0`
  - `generation.magnitudeBias`: `0.02` to `0.5`
  - `generation.populationBias`: `-1.0` to `1.0`
  - `generation.clustering`: `0.0` to `1.0`
  - `generation.discFlatness`: `0.0` to `1.0`
  - `generation.discFalloff`: `0.5` to `10.0`
  - `generation.bandBoost`: `0.0` to `10.0`
  - `generation.bandSharpness`: `1.0` to `50.0`
  - `generation.bulgeIntensity`: `0.0` to `20.0`
  - `generation.bulgeWidth`: `0.01` to `1.57`
  - `generation.bulgeHeight`: `0.01` to `1.0`
  - `generation.bulgeSoftness`: `0.0` to `1.0`
  - `generation.bulgeNoiseScale`: `0.0` to `100.0`
  - `generation.bulgeNoiseStrength`: `0.0` to `1.0`
- **Cross-field rules** (`src/Core/Generation/GenerationSettingsValidator.cpp:94-102`):
  - `maxMagnitude > minMagnitude + 1.17` (`kHeroMagnitudeSeparation = 1.17`; equality fails — error message `"MaxMagnitude does not exceed MinMagnitude by hero separation."` field `generation.maxMagnitude`).
  - `heroCount <= count / 4` (integer division — error `"HeroCount exceeds Count divided by four."` field `generation.heroCount`). E.g. `count = 1000` allows max `heroCount = 250` (and UI minimum `heroCount` is `16` so `count >= 64` satisfies `heroCount >= 16`).
- Default recipe (`assets/config/default.recipe.json` and `GenerationSettings{}`): `Count = 50,000`, `HeroCount = 128`, `Seed = 12345`, `MinMagnitude = -1.0`, `MaxMagnitude = 10.0`, `MainSequenceStrength = 0.8`, `RedGiantFrequency = 0.05`, `ColorSaturation = 1.0`, `MagnitudeBias = 0.25`, `PopulationBias = 0.0`, `Clustering = 0.6`, `DiscFlatness = 0.85`, `DiscFalloff = 3.0`, `BandBoost = 0.0`, `BandSharpness = 20.0`, `BulgeIntensity = 5.0`, `BulgeWidth = 0.5`, `BulgeHeight = 0.5`, `BulgeSoftness = 0.0`, `BulgeNoiseScale = 20.0`, `BulgeNoiseStrength = 0.0`.
- Default output STRC metadata and in-memory `Catalog` fields: `50,000` stars, `HeroCount` = `heroCountActual` (`heroes.size()`, `128` for default recipe — `StrcWriter` also computes header hero count from hero flags), `Origin = CatalogOrigin::Procedural`, `ReadOnly = false`, `HasCustomName = true`, `DisplayName = "Procedural Sky"`, `Rotation = (0, 0, 0)`, `CreatedUtc = ""` (cleared), in-memory `SourceName = "TheStars"`, `SourceVersion = "1"`, `DataLicense = ""` (these three string fields are not in STRC binary so reload yields empty strings), `GenerationSeed = settings.Seed`, `GenerationParams` populated from recipe fields in exact 8-slot order `[minMag, maxMag, magnitudeBias, clustering, populationBias, mainSequenceStrength, redGiantFrequency, discFlatness]` (`ProceduralCatalogGenerator.cpp:248-255`), and `RecipeVersion = recipe.AlgorithmVersion` (`1` in memory; `std::nullopt` on STRC reload). STRC v6 header flags = `6` (`HasCustomName` `2` + `IsProcedural` `4`, `ReadOnly` bit `0` clear).

### 4.3 Runnable `TheStarsGenerate` commands (online and offline configure)

From repository root (writes temporary files into `build/`; offline path uses existing local checkout at pinned commit):

Online configure/build/run/validate:
```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural
"$CMAKE" --build build/procedural --config Release --target TheStarsGenerate
./build/procedural/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/user_procedural.bin --overwrite
python tools/validate_catalog.py build/user_procedural.bin
rm -f build/user_procedural.bin
```
Expected final two lines for the default recipe run above (also shown in [BUILDING.md](BUILDING.md)):
```text
Generated 50000 stars to build/user_procedural.bin
Validation passed: build/user_procedural.bin (50000 stars).
```

Offline configure (nlohmann/json pinned commit `55f93686c01528224f448c19128836e7df245f72`, must contain `include/nlohmann/json.hpp`; optional ImGui override needed only when generator target sources are configured — `TheStarsGenerator` is always declared on `WIN32`, so offline clean configure also needs `FETCHCONTENT_SOURCE_DIR_IMGUI` if `build/windows-msvc/_deps/imgui-src` is not reused via `FETCHCONTENT_BASE_DIR`):

**Important offline nuance**: root `CMakeLists.txt` calls `thestars_acquire_nlohmann_json()` and `thestars_acquire_imgui()` unconditionally on `WIN32` (`CMakeLists.txt:7` and `:88`), and `add_executable(TheStarsGenerator ...)` is always declared on `WIN32` even when building only `--target TheStarsGenerate`. Therefore **clean offline configure** requires BOTH local source overrides (or `FETCHCONTENT_BASE_DIR` already populated):
```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural-offline \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="C:/path/to/nlohmann-json" \
  -DFETCHCONTENT_SOURCE_DIR_IMGUI="C:/path/to/imgui" \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON
"$CMAKE" --build build/procedural-offline --config Release --target TheStarsGenerate
```
`tools/README.md:107-119` and [BUILDING.md](BUILDING.md) show nlohmann-only offline overrides — those work when the build directory already has `imgui` populated (or `FETCHCONTENT_BASE_DIR` set), whereas on a **brand-new** offline build directory `imgui` also must be supplied (or network fetch enabled once). Setting `FETCHCONTENT_FULLY_DISCONNECTED=ON` skips all download/update steps. `FETCHCONTENT_BASE_DIR=<dir>` reuses a shared `_deps` cache without re-cloning.

## 5. Determinism and Reproducibility Guarantees

- **Procedural catalog determinism** (AC7): `ProceduralCatalogGenerator::Generate` validates the complete recipe first (`GenerationSettingsValidator`) and returns `Catalog` with `CatalogId{}` (`{0,0}`, `ProceduralCatalogGenerator.cpp:261`). Identical complete recipes (`AlgorithmVersion = 1`) produce identical `StarRecord` sequences, IDs, and metadata values — `Catalog::operator==` (default field-wise comparison, including `Id()` which is `{0,0}` on both) holds across clean processes and Debug/Release runs. Cooperative cancellation via optional `cancelFlag` is checked at deterministic safe points (start/loop, after loops, after sort, before return) and yields `ErrorCode::Cancelled` without partial output.
- **Byte-identical STRC output**: `ProceduralCatalogGenerator` sets `CreatedUtc` to `""` (`metadata.CreatedUtc.clear()` — never wall-clock time), fixed `DisplayName`, `SourceName`/`SourceVersion`, and deterministic `GenerationParams`, and `StrcWriter` writes deterministic v6 binary fields from stars and metadata. `TheStarsGenerate` STRC output bytes are therefore byte-identical across clean processes and across Debug and Release builds for the same recipe file (`tools/README.md:70` verified by tests; `CatalogId` and `RecipeVersion` are not stored in STRC).
- **Cooperative cancellation in generator UI**: `ProceduralCatalogGenerator::Generate(recipe, &cancelFlag)` polls `cancelFlag` only at safe points (loop, sort, validation) and returns `ErrorCode::Cancelled` (`16`) on cancellation without partial catalog (`ProceduralCatalogGenerator.h` doc comment). Cancelled/stale worker results never publish into active catalog in generator.
- **HYG conversion determinism**: `convert_hyg_catalog` sorts with Python stable sort (ties preserve input CSV row order), uses fixed seed `42` and zero `genParams`, and atomic write; `build_real_sky.py` uses fixed date `2026-12-24T00:00:00Z`. `build_expanded_sky.py` uses deterministic gzip and deterministic slice/sort rules. Legacy recipes imported from older Cinematic Shaders catalogs do not promise exact regeneration of original legacy seeds (`DESIGN_SPEC` assumptions) — procedural reproducibility applies to complete current `GenerationRecipe` JSON with `algorithmVersion = 1`.

## 6. Data Licensing and Attribution (Distinct Terms)

Code is MIT-licensed (`../LICENSE`); star catalog data is separately licensed. Always read both `../DATA_LICENSE.txt` and `../THIRD_PARTY_NOTICES.md` before redistributing `.bin` or `.csv.gz` data. TheStars code license **never** overrides or replaces data licenses.

### 6.1 HYG Database v42 (CC BY-SA 4.0) — including `RealSky.bin`

- **Applies to**: `assets/catalogs/RealSky.bin` (HYG-only: 109,400 stars derived from HYG v42, **no Tycho-2 rows**) and the HYG-derived rows of expanded files.
- **Copyright**: Astronexus (HYG Database), derived from `hyg_v42.csv` (HYG v42), including data associated with ESA's **Hipparcos** mission (source project credits ESA and Hipparcos satellite).
- **License**: Creative Commons Attribution-ShareAlike 4.0 International (**CC BY-SA 4.0**).
  - License URL: <https://creativecommons.org/licenses/by-sa/4.0/>
  - Source URL: <https://github.com/astronexus/HYG-Database>
- **Obligations**: provide appropriate attribution (Astronexus / HYG Database v42, ESA Hipparcos data credit), retain copyright/license notices, indicate changes if adapted (conversion to STRC, selection/filtering), and distribute HYG-derived adaptations under the same CC BY-SA 4.0 license (ShareAlike).
- `assets/catalogs/RealSky.bin` contains **only** HYG-derived stars and remains **CC BY-SA 4.0 only** (not subject to Tycho-2 CC BY-NC NonCommercial terms).

### 6.2 Tycho-2 Catalogue (CC BY-NC 3.0 IGO) — expanded datasets only

- **Applies to**: non-Hipparcos Tycho-2 rows in `assets/data/hyg_v42_tycho2_400k.csv.gz`, `assets/catalogs/hyg_v42_tycho2_250k.bin`, and `assets/catalogs/hyg_v42_tycho2_400k.bin` (and any combined expanded dataset containing them).
- **Citation / authors**: The Tycho-2 Catalogue, CDS VizieR `I/259/tyc2`; authors Hog E., Fabricius C., Makarov V.V., Urban S., Corbin T., Wycoff G., Bastian U., Schwekendiek P., Wicenec A.; references `2000A&A...355L..27H` (2000A&A...355L..27H) and `2000A&A...357..367H` (2000A&A...357..367H).
  - Source URL: <https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259>
- **License**: Creative Commons Attribution-NonCommercial 3.0 IGO (**CC BY-NC 3.0 IGO**).
  - License URL: <https://creativecommons.org/licenses/by-nc/3.0/igo/>
  - **NonCommercial restriction**: Tycho-2 portions and combined expanded catalogs/datasets containing them carry **CC BY-NC 3.0 IGO** terms including **NonCommercial** use only. Commercial distribution/use of expanded files must not be assumed permitted by CC BY-SA alone.
- **Combined terms**: expanded `.csv.gz` and `.bin` files are **NOT CC BY-SA-only** and **NOT CC BY-SA-only-licensed**. HYG-derived rows remain under CC BY-SA 4.0 (Astronexus attribution and ShareAlike) and Tycho-2-derived rows and combined datasets remain subject to CC BY-NC 3.0 IGO (NonCommercial). Distribution and use of packages containing expanded files must comply with **both** licenses and preserve **all** notices.
- **Install-tree and release package scope**: `cmake --install` (`cmake/packaging.cmake`) and the official release binary archive `TheStarsGenerator-0.1.0-win-x64.zip` deliberately copy the entire `assets/` directory, including expanded NonCommercial files and `.csv.gz`, into **every** install prefix and package root — even if your application only loads `RealSky.bin`. Both `cmake --install` prefixes and the official release ZIP ship prominent NonCommercial notices in root `README.md` (`cmake/PackageREADME.md`) alongside `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, and `assets/data/` verbatim notices. Any redistribution of these install trees or packages must comply with **both** CC BY-SA 4.0 and CC BY-NC 3.0 IGO (**NonCommercial**) terms and keep all notices intact; the combined data is **not CC BY-SA-only**. Only a separately curated downstream distribution that actually removes every expanded Tycho-2-derived file can be HYG-only, and such curation is outside the official release archive.

### 6.3 Notices and files to ship

| Notice file | Purpose | Link |
|---|---|---|
| `LICENSE` | Project MIT code license (DGerry83 and TheStars contributors) | [LICENSE](../LICENSE) |
| `DATA_LICENSE.txt` | Data license statement for HYG CC BY-SA 4.0 and Tycho-2 CC BY-NC 3.0 IGO (installed by `packaging.cmake`) | [DATA_LICENSE.txt](../DATA_LICENSE.txt) |
| `THIRD_PARTY_NOTICES.md` | Third-party credits and full embedded MIT license texts for Dear ImGui and nlohmann/json (installed by `packaging.cmake`) | [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) |
| `assets/data/hyg_v42_tycho2_NOTICE.txt` | Verbatim source notice (byte-pinned; `packaging.cmake` installs all `assets/` so present under `assets/data/` in install trees) | [hyg_v42_tycho2_NOTICE.txt](../assets/data/hyg_v42_tycho2_NOTICE.txt) |
| `assets/data/Tycho2_ReadMe.txt` | Verbatim upstream Tycho-2 CDS ReadMe (byte-pinned; installed under `assets/data/`) | [Tycho2_ReadMe.txt](../assets/data/Tycho2_ReadMe.txt) |

Procedurally generated catalogs created solely by `ProceduralCatalogGenerator` without HYG-derived catalog input are original works and are **not** HYG derivatives (`DATA_LICENSE.txt:19-20`). However, catalogs converted from HYG CSV or expanded CSV always retain their underlying HYG and/or Tycho-2 data licensing regardless of conversion into binary form.
