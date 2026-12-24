# Chunk Contract: HYG Row Transformation

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C11
## Advances Milestone: M4

### Scope

- Implement standard-library Python color/temperature/spectral/normalization functions and typed HYG CSV row reading.
- Transform HYG rows into C07 `StarRecord` values with deterministic origin/ordinal IDs, apparent visual magnitude, and source-line diagnostics.
- Add an original synthetic CSV fixture and focused color/row tests. Do not add conversion/validation CLIs or generate the full real-sky asset.

### Inputs (must exist before starting)

- M3 is complete at `4d15a6a`; C07 `StarRecord`, `SourceRecordId`, enums, and checked codec are available.
- Source behavior reference is `CinematicShaders/HipparcosData/Tools/convert_hyg.py`.
- `tools/thestars/`, `tests/Python.Tests/`, and `tests/data/` exist.

### Outputs (must be created/changed)

- `tools/thestars/color.py`
- `tools/thestars/hyg_csv.py`
- `tests/Python.Tests/test_color.py`
- `tests/Python.Tests/test_hyg_csv.py`
- `tests/data/synthetic_stars.csv`
- No native C++ or binary real-sky asset changes.

### Constraints

- Python 3.11+ standard library only.
- Read an explicit CSV path with UTF-8 and `csv.DictReader`; report 1-based physical source lines including the header.
- Required schema fields: `id`, `hip`, `x`, `y`, `z`, `mag`, `ci`, `dist`, `proper`, `spect`.
- Skip Sol, distances >=100000 pc, missing/zero/non-finite positions, invalid magnitudes, and invalid required numeric fields. Invalid/missing distance maps to unknown unless it is negative or >=100000; strict mode raises on the first invalid row, default mode records/skips invalid rows.
- Normalize direction and negate Y exactly once. Apparent magnitude comes from `mag`, never `absmag`.
- Use Ballesteros B-V temperature conversion with source-compatible clamps/defaults, Tanner Helland blackbody RGB, and O/B/A/F/G/K/M/L spectral mapping.
- Named non-Sol stars receive the hero flag. Nonzero HIP uses its exact ID; zero/missing HIP uses C07's deterministic bit-63 source-row ordinal mapping. Preserve positive known distance in parsecs.
- Return typed stars plus structured accepted/rejected counts and line/field diagnostics. Sorting/output-file behavior belongs to C12.
- No fixed source-repository path, network access, Polaris debug behavior, or automatic subset generation.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Run all Python tests with `PYTHONPATH=tools`; existing 37 plus new tests pass.
- Cover blackbody/temperature/spectral boundaries, normalization, Sol/parallax/position/magnitude filtering, Y flip, named hero flags, missing HIP/distance/color index, strict and lenient diagnostics, required columns, UTF-8 input, and physical line numbers.
- Run full Debug CTest and the version scenario.
- Clean Python caches after verification.
- These checks establish the transformation contract consumed by C12.

### Rollback

- Revert only C11 Python modules/tests and `synthetic_stars.csv`.
