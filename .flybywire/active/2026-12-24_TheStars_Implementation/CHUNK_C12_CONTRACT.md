# Chunk Contract: HYG Conversion CLI

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C12
## Advances Milestone: M4

### Scope

- Implement the user-facing `tools/convert_hyg.py` CLI and reusable conversion function using C11 transformation and C07 codec.
- Add stable report formatting in `tools/thestars/reports.py`.
- Support explicit input/output, display name, brightest-N limit, strict mode, and overwrite protection.
- Add synthetic CLI/API success/failure tests. Do not generate the full RealSky asset or implement the validator CLI.

### Inputs (must exist before starting)

- C11 is committed in `dac7c86`; `transform_hyg_csv` and structured diagnostics are available.
- C07 codec is available; synthetic CSV fixture exists.
- Approved CLI strings/options are in design Sections 7 and 9.

### Outputs (must be created/changed)

- `tools/convert_hyg.py`
- `tools/thestars/reports.py`
- `tests/Python.Tests/test_convert_hyg.py`
- No full HYG binary or native changes.

### Constraints

- Python standard library only.
- CLI options: `--input`/`-i`, `--output`/`-o`, `--name`, `--limit`, `--strict`, `--overwrite`. Input/output are required; limit 0 keeps all valid stars and negative limits are errors.
- Sort accepted stars brightest-first by apparent magnitude with stable deterministic ordering. Apply optional limit after sorting; no automatic 80k/50k/20k/debug outputs.
- Produce v6 with real-sky/non-procedural flags, read-only enabled, HasCustomName when a display name is supplied, generation seed 42, zero legacy generation params, zero rotation by default, and an empty date by default for reproducible bytes.
- Zero accepted rows is an error. Preserve accepted/filtered/rejected counts in the conversion report.
- Use checked same-directory temporary output, flush/fsync/close, `os.replace` commit, overwrite protection, and failure cleanup. Parent directory must already exist.
- Expose a reusable Python conversion function for C13 that accepts metadata values including rotation/date without requiring global state.
- CLI prints conversion summary and written path on success; actionable errors go to stderr with nonzero exit. Argparse usage errors use exit 2.
- No network, fixed input path, KSP/Unity dependency, Polaris behavior, or automatic subset generation.
- Do not commit; the implementation lead reviews and commits.

### Verification

- Run all Python tests; existing 68 plus new CLI/API tests pass.
- Test default conversion, stable brightest-first sorting, limits, strict/lenient behavior, display name/flags, deterministic repeated bytes, zero-valid input, invalid input/options, overwrite/no-overwrite, parent/write failure cleanup, and direct validation of output through C07.
- Run full Debug CTest and version scenario.
- Clean Python caches and temporary outputs.
- These checks provide the reusable converter required by C13.

### Rollback

- Revert only C12 CLI/report/test files.
