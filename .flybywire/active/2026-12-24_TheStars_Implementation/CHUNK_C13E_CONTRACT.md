# Chunk Contract: Expanded HYG + Tycho-2 Catalog Package

## Plan: TheStars Implementation — user-directed scope addition
## Date: 2026-12-24
## Chunk ID: C13E
## Advances Milestone: M4 expanded-data extension

### Scope

- Incorporate Cinematic Shaders commit `1a05eab Add expanded HYG and Tycho-2 star catalogs` as a supported real-sky data source.
- Add transparent gzip CSV input support to the existing HYG reader using Python standard library.
- Package the expanded 400,000-row CSV as gzip because the source CSV is 105 MB and exceeds GitHub's 100 MB file limit.
- Generate nested 250,000- and 400,000-star v6 binaries through the checked C12 converter; no hand-edited binary data.
- Preserve HYG CC BY-SA 4.0 and Tycho-2 CC BY-NC 3.0 IGO attribution/noncommercial notices in source, documentation, and install packages.
- Add synthetic gzip and full expanded-asset tests. Schedule both expanded binaries for C22 render acceptance and M11 performance coverage.

### Inputs (must exist before starting)

- C13 is complete and pushed at `a555d4a`; HYG converter/validator and `RealSky.bin` are green.
- Source commit `1a05eab` is clean on Cinematic Shaders master/origin.
- Read-only sources:
  - `HipparcosData/hyg_v42_tycho2_400k.csv`
  - `HipparcosData/hyg_v42_tycho2_250k.bin`
  - `HipparcosData/hyg_v42_tycho2_400k.bin`
  - `HipparcosData/hyg_v42_tycho2_NOTICE.txt`
  - `HipparcosData/Tycho2/ReadMe`
  - `HipparcosData/Tycho2/NOTICE.txt`
- Existing source assets already pass TheStars validator at 250,000 and 400,000 stars.

### Outputs (must be created/changed)

- Minimal `tools/thestars/hyg_csv.py` update for `.csv.gz` input, with unchanged plain CSV behavior.
- `tools/build_expanded_sky.py` for explicit expanded CSV input/output directory, limit, overwrite, and approved metadata.
- `assets/data/hyg_v42_tycho2_400k.csv.gz` compressed deterministically from the source CSV.
- `assets/data/hyg_v42_tycho2_NOTICE.txt` and `assets/data/Tycho2_ReadMe.txt` copied without content edits.
- `assets/catalogs/hyg_v42_tycho2_250k.bin` and `hyg_v42_tycho2_400k.bin` generated through C12.
- Focused Python tests for gzip input and expanded assets; `tools/README.md`, root `README.md`, `DATA_LICENSE.txt`, and `THIRD_PARTY_NOTICES.md` updated for Tycho-2.
- Planning artifacts updated to require both expanded assets in C22 render verification and M11 benchmark coverage.

### Constraints

- Python standard library only. Plain UTF-8 CSV and CRLF behavior remain unchanged; `.csv.gz` uses `gzip.open(..., mode="rt", encoding="utf-8", newline="")` with the same `csv.DictReader` pipeline.
- Preserve every valid HYG row and only existing non-Hipparcos Tycho-2 rows from the expanded CSV. No raw TSV download or re-query is needed for this package.
- Output names remain `hyg_v42_tycho2_250k.bin` and `hyg_v42_tycho2_400k.bin`. Display names are `HYG v42 + Tycho-2 Brightest 250k` and `400k` respectively.
- Generated outputs use v6, read-only/custom-name/non-procedural flags, seed 42, zero generation params, deterministic date `2026-12-24T00:00:00Z`, and the source binaries' actual rotation (inspect rather than assume).
- Verify count, hero count, file size, unique canonical IDs, brightness ordering, and record multiset equality against the corresponding source binary. Order may differ because the approved C12 converter sorts globally by apparent visual magnitude; compare records independently of order and investigate any content mismatch.
- Keep full TYC identifiers and source BT/VT fields in the compressed CSV. The legacy binary continues to store HIP=0, unknown distance, and SpectralType=Unknown for Tycho-only records.
- Tycho-2 is CC BY-NC 3.0 IGO, including noncommercial restrictions. Do not describe the combined data as CC BY-SA-only.
- Do not modify Cinematic Shaders. Do not commit or push; the implementation lead reviews, commits, and pushes.

### Verification

- Run all Python tests, including plain/gzip equivalence and committed expanded-asset properties.
- Run the builder from the packaged gzip to regenerate both binaries; validate both with `tools/validate_catalog.py`.
- Compare generated record multisets to the corresponding source binaries read-only and inspect source/destination metadata independently.
- Verify deterministic gzip and catalog regeneration hashes, source notices, and Release install contents.
- Run Debug/Release builds and full CTest plus version scenarios.
- Run documented user commands for expanded validation and limited expanded-CSV conversion.
- Clean temporary outputs and Python caches.
- C22 must later load/render both expanded catalogs; M11 must include the 400k catalog in measured benchmarks.

### Rollback

- Revert C13E code/docs and remove generated expanded assets if any content/license verification fails. Preserve the existing HYG-only tools and RealSky.bin.
