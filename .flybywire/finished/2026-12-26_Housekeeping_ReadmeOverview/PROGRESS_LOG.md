# Progress Log: Root README Overview Cleanup
## Date: 2026-12-26

### Phase 0 — Discovery

- Current root README: 276 lines mixing overview with detailed manuals.
- Discovery and destinations: [DISCOVERY_LOG.md](DISCOVERY_LOG.md).
- Baseline commit: `6200b93`; no runtime changes intended.

### Phase 1 — Triage and Contract

- Approved target contract: [HOUSEKEEPING_CONTRACT.md](HOUSEKEEPING_CONTRACT.md).
- Structural scope: [STRUCTURAL_RECOMMENDATIONS.md](STRUCTURAL_RECOMMENDATIONS.md).
- Root README target: concise overview, approximately 100 lines or fewer.
- Detailed build destination: `docs/BUILDING.md`.
- Runtime/public interface/schema/shader/asset changes: none.


### Phase 2 — Execution and Verification Evidence (2026-12-26 — Housekeeping Agent)

- **Onboarding & frozen gate pre-check**: Read `AGENTS.md`, `README.md`, `HOUSEKEEPING_CONTRACT.md`, frozen `GATES.md`, `DISCOVERY_LOG.md`, `STRUCTURAL_RECOMMENDATIONS.md`, `CORE_PROTOCOLS.md`, `Housekeeping.md`, and environment cache `.flybywire/knowledge/ENVIRONMENT.md`. Cache valid (project root match, Git Bash `/usr/bin/bash` GNU bash `5.2.37(1)-release (x86_64-pc-msys)`, chaining operator `&&`); single verify probe `pwd && git status --short --branch` passed (`pwd` = `/c/Users/Matt/source/repos/TheStars`); scope directory R/W verified. Baseline `HEAD` = `6200b930fe45384f35bc10996f8062984082a394` (`6200b93`) == `origin/main` (previous Star Splat audit deliverables already committed in `6200b93`); workspace had only untracked session files under `.flybywire/active/2026-12-26_Housekeeping_ReadmeOverview/`. Frozen gates green at start (baseline committed, no behavior change intended, Phase 2 explicitly approved by user, public interfaces locked, rollback via `git restore` to `6200b93` available).
- Frozen `GATES.md` **not edited**: SHA-256 before and after = `d7e38cb567220330bb8b93173199a9911000a5199acb4545a2fe34fee40a1c39` (internal `PENDING` rows and `PENDING` Session Verdict left untouched by freeze rule; gate verdict evidence recorded here).
- No commit, no push: `HEAD` remains `6200b93` == `origin/main` after all edits and verification.

#### Gate Verdict Evidence (recorded in log; `GATES.md` file unchanged)

| Gate | Verdict | Evidence |
|---|---|---|
| Behavior Lock | **PASS** | Runtime/public/schema/shader/catalog/asset diff vs `HEAD` is empty (`git diff --name-only HEAD -- include src shaders assets examples tools CMakeLists.txt CMakePresets.json cmake/packaging.cmake cmake/dependencies.cmake cmake/shaders.cmake` -> `''`). Full Debug and Release CTest `38/38` pass; extracted package `--version`/`--smoke` pass. |
| Build Green | **PASS** | `test_doc_audit.py` `10/10` OK; full Python discovery `132/132` OK; main Debug & Release builds `rc=0` with `0` warnings; full Debug CTest `38/38` (`rc=0`) and full Release CTest `38/38` (`rc=0`) first run. |
| Scope Frozen | **PASS** | Non-session changes are **exactly the 8 approved files** (7 modified + 1 new `docs/BUILDING.md`), listed below. `docs/INTEGRATION.md`, `cmake/packaging.cmake`, `tools/build_release_package.py` verified unchanged. Only session files under this session's `.flybywire/active/...` folder added/modified as session artifacts. |
| Interface Lock | **PASS** | `include/` and `src/` diff = `''`; public headers, API signatures, and shared state completely untouched. |
| Content Preservation | **PASS** | Destination inventory below maps every root README section; stale root cross-reference line numbers replaced; source `test_doc_audit.py` link audit passes and extracted binary/source package link audits report `0` errors including `docs/BUILDING.md`. |
| Rollback Plan | **PASS** | Baseline `6200b93` committed and clean pre-edit; rollback = `git restore --source=HEAD -- README.md cmake/PackageREADME.md docs/CATALOGS.md docs/GENERATOR.md docs/PERFORMANCE.md docs/VALIDATION.md tests/Python.Tests/test_doc_audit.py` and delete untracked `docs/BUILDING.md` (never executed — deliverable kept). |

#### Before State and Section Inventory (Baseline `HEAD:README.md`)

- Root `README.md` before: **276 lines** (`wc -l`/`splitlines` = 276, LF endings), SHA-256 `705f357a5cb97ac07848c90e194ec7496ff74c4400ea447fedd4ee3b33ab3410`.
- Baseline doc audit before editing: `python -B tests/Python.Tests/test_doc_audit.py` -> `rc=0`, `Ran 9 tests in 0.243s`, `OK`. Baseline full Python discovery -> `131` test cases (`count= 131`).
- Baseline protected snapshot recorded before any edits: `3,205` protected `build/` files outside `windows-msvc` and temp work (SHA-256/size/`mtime_ns`), real APPDATA `['session.json', 'settings.json']` hashes/mtimes, `Documents/TheStars` absent, `CMakeCache.txt` backed up.

| Before range | Lines | Section (and subsections) |
|---|---:|---|
| 1–6 | 6 | `# TheStars` title and 2 purpose paragraphs |
| 7–15 | 9 | `## Current Status` |
| 16–25 | 10 | `## Documentation Guides` |
| 26–35 | 10 | `## Requirements` |
| 36–67 | 32 | `## Configure, Build, and Test` |
| 68–120 | 53 | `## TheStars Generator Usage` (incl. `### Asynchronous Generate, Cancel, and Supersession` 98–108, `### GPU Timing and Performance Tab` 109–115, `### Interactive session cleanup and --smoke responsiveness checks` 116–120) |
| 121–165 | 45 | `## GPU Timing Benchmarks (TheStarsBenchmark)` |
| 166–194 | 29 | `## Catalog Conversion and Validation Quick Start` |
| 195–252 | 58 | `## Procedural Catalog Generation (TheStarsGenerate)` (incl. `### Offline / vendored nlohmann/json builds` 230–252) |
| 253–266 | 14 | `## Repository Layout` |
| 267–270 | 4 | `## Dependencies` |
| 271–276 | 6 | `## Licensing` |

#### Unique-Content Destinations and Verification Mapping

Existing dedicated guides were checked topic-by-topic before rewriting root (they already contain most detailed generator/timing/benchmark/catalog material, including E7 zero-bloom pass masks). Destinations below were verified by line number after edits:

| Before root README section | After root README destination | Detailed guide destination(s) and verification notes |
|---|---|---|
| Title/purpose (1–6) | `README.md:1–6` + new `## Features` `13–18` | Purpose/features kept concise; Core library, catalog tools, and reference app summarized. |
| `Current Status` (7–15) | `README.md:7–12` | Summary kept in root; design/agent links kept to `AGENTS.md` and approved `DESIGN_SPEC.md` (both verified source links). |
| `Documentation Guides` (16–25) | `README.md:52–62` `## Documentation Index` | Adds `BUILDING.md` link; keeps all 5 existing guides + `tools/README.md` + MinimalD3D11 README + package README note. Package links mirrored in `cmake/PackageREADME.md` Documentation and Example Index. |
| `Requirements` (26–35) | `README.md:19–24` `## Requirements` | Full detail + `fxc` discovery in `docs/BUILDING.md:11–18` §1 and dependency pins table `docs/BUILDING.md:126–131` (within §4 `120–151`). |
| `Configure, Build, and Test` (36–67) + Release commands (246–252) | `README.md:25–38` `## Quick Configure, Build, and Test` | `docs/BUILDING.md` §2 presets (`19–40`), §3.1 PATH presets & preset-CWD note (`41–59`), §3.2 machine VS CMake/CTest paths (`60–83`), §3.3 target builds & `-B` alternate dirs (`84–103`), §3.4 Python tests/doc audit (`104–119`); bootstrap `--version` in §3.2 and root README. `docs/VALIDATION.md` §1–§2 also retains existing build/test entry points. |
| `TheStars Generator Usage` (68–97) | `README.md:39–51` `## Run TheStars Generator` (3 CLI modes + concise persistence/default bullets + links) | Already covered and verified in `docs/GENERATOR.md`: CLI exit codes §1.2 (`8–37`, lines 25–28 table), smoke env vars §1.3 (`38–62`, line 44/46 table), `RealSky.bin` lookup/fallback §1.4 (`63–82`), layout §2 (`83–94`), controls/capture §3 (`95–110`), rotation/PSF `Legacy 0.5 px` / Angular / FOV (`195–230` and line 102 `60° -> 57.0°` example), save/unlock/rotation §6.4 (`343+`), storage schema `schemaVersion 1` §7.1 (`383–394`). |
| `Asynchronous Generate, Cancel, and Supersession` (98–108) | Cross-linked from `README.md:46–50` and guide index | `docs/GENERATOR.md` §6.3 (`309–342`) already covers submit/supersession/Pending/drain latency definition (`GenerationProgress`, `LastGenerationElapsedMs`, quiet Cancel). **Added missing `DeleteActiveCatalog`** to the external-invalidation list at `GENERATOR.md:331` after verifying `src/Application/Generator/GeneratorPresenter.cpp:321` calls `InvalidateGenerationForExternalChange()`. |
| `GPU Timing and Performance Tab` (109–115) | Cross-linked to `PERFORMANCE.md` via `README.md:61` index | Already accurately covered in `docs/PERFORMANCE.md`: `RenderStatistics` fields/validity §2 (`18–48`, exact active masks at line 38), query ring (`kGpuTimerRingCapacity = 4`, `16` timestamps + `1` disjoint per slot = 68 queries) and `DONOTFLUSH` rules §3 (`49–73`, line 51), Performance tab mapping §4 (`74–86`). **Stale root claims not carried forward**: old root line 112 said SoftHdr marks 5 passes valid "regardless of BloomIntensity" and old line 162 said benchmark "SoftHdr expects all 6" — checked `D3D11GpuTimer.cpp:58–60` `ActiveMaskForMode` (`softZeroBloom` -> mask `0x21` StarSplat+Composite at `BloomIntensity == 0`) and `BenchmarkRunner.cpp` `ExpectedPassActive` (`BloomIntensity == 0` expects only StarSplat & Composite; nonzero SoftHdr expects 5; `Upscale` folded/inactive). Linked to accurate `PERFORMANCE.md` instead of propagating stale text. |
| `Interactive session cleanup and --smoke responsiveness` (116–120) | `README.md:47` concise `--smoke` isolation bullet | `docs/GENERATOR.md` §1.3 lines 44–46 cover `THESTARS_SMOKE_APPDATA_DIR`, `THESTARS_PREVIEW_BMP_PATH`, and `THESTARS_SMOKE_METRICS_PATH` (line 46 lists exact C34 and `async*` metrics keys); persistence paths §7.1 (`383–389`). |
| `GPU Timing Benchmarks (TheStarsBenchmark)` (121–165) | Index cross-links at `README.md:50` and `61` | `docs/PERFORMANCE.md` already covers all flags/bounds/defaults (`--bloom-intensity`, `--capture-dir`, `--custom` rules) §5.2 (`107–133`), syntax/exit codes §5.1–5.3 (`91–106`, `134–156`), matrices/custom matrix/dedup/stats/`referenceGrade` §6 (`171–235`), JSON/CSV/Markdown schema §7 (`236–272`), safe repro commands without touching retained reports §9 (`346–375`), and `benchmark_pixels.py` pack/compare/noise. |
| `Catalog Conversion and Validation Quick Start` (166–194) | `README.md:58` index link + `## Licensing` `70–75` | `docs/CATALOGS.md` §2 Python tools (`102–227`): flag table `--input`/`--name`/`--limit`/`--strict`/`--overwrite` (`111–122`), quick examples including `tests/data/synthetic_stars.csv --limit 2` (`169`) and `.csv.gz --limit 5000` (`173`), validation exit codes/output (`157–160`). Root's `--limit 10000 --name "HYG v42 Sample"` was an example combination of those two documented flags. Asset tables and HYG/Tycho-2 license scope in `CATALOGS.md` §3 (`228–243`) and §6 Data Licensing (`342+`) and `tools/README.md`. |
| `Procedural Catalog Generation (TheStarsGenerate)` (195–229) | Index link at `README.md:58`; build/run example in `BUILDING.md` | `docs/CATALOGS.md` §4 (`244–333`): §4.1 syntax/exit codes `0/1/2`/overwrite/missing parent (`248–264`), §4.2 recipe 22 keys/`schemaVersion 1`/defaults/flags `6` (`266–301`), §4.3 online/offline run & validate commands with exact expected output (`303–333`). Updated two stale root line-number refs in `CATALOGS.md` (`README.md:216-217` and `README.md:225-228`) to point to `BUILDING.md` (and exact `tools/README.md:107-119`). Also runnable example in `docs/BUILDING.md` §4 (`120–151`). |
| `Offline / vendored nlohmann/json builds` (230–245) | Linked from Requirements/Quick Start to `BUILDING.md` | `docs/BUILDING.md` §4 (`120–151`) full pins/privacy table and offline FetchContent rules, including clean-tree Windows requirement for **both** `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` and `FETCHCONTENT_SOURCE_DIR_IMGUI` (verified `CMakeLists.txt:7` and `:84` unconditional acquire on Windows configure). Fixes incomplete impression of old root single-nlohmann block (cross-checked against accurate `tools/README.md:107–119` and `CATALOGS.md` offline nuance). Also `docs/VALIDATION.md` §1 offline block. |
| `Repository Layout` (253–266) | `README.md:63–69` `## Repository Overview` | Compact bullets covering all 11 directory names (`include/TheStars/`, `src/Core/`, `src/Application/`, `src/Infrastructure/`, `shaders/`, `tools/`, `assets/`, `examples/`, `tests/`, `docs/`, `.flybywire/`). |
| `Dependencies` (267–270) | Requirements summary link `README.md:23` | `docs/BUILDING.md` §4 pins/privacy/build-time ImGui shader table; `docs/INTEGRATION.md` and `THIRD_PARTY_NOTICES.md` already contain pins and target export scope (`INTEGRATION.md` needed no edit — 0 missing mapped items). |
| `Licensing` (271–276) | `README.md:70–75` `## Licensing` | Concise summary **retains all 4 canonical URLs** (`creativecommons.org/licenses/by-sa/4.0/`, `github.com/astronexus/HYG-Database`, `creativecommons.org/licenses/by-nc/3.0/igo/`, `cdsarc.cds.unistra.fr/viz-bin/cat/I/259`), `CC BY-SA 4.0`, `CC BY-NC 3.0 IGO`, `NonCommercial`, `not CC BY-SA-only`, install-tree `assets/` scope, procedural original-work note, and `LICENSE`/`DATA_LICENSE.txt`/`THIRD_PARTY_NOTICES.md`/`CATALOGS.md` links. Satisfies all `LicenseAndImageAuditTests` checks. |

Additional surgical cross-reference fixes and edits:

- `docs/GENERATOR.md:516` and `:531`: stale `` `README.md:104` `` line-number citations replaced with `[PERFORMANCE.md](PERFORMANCE.md)` section 4 links (content unchanged in meaning, now durable link instead of brittle line number).
- `cmake/PackageREADME.md`: `Five guides` -> `Six guides` in layout block (`docs/` now has 6 top-level `.md` guides); added `docs/BUILDING.md` bullet to Documentation and Example Index with package-valid link `](docs/BUILDING.md)`. Licensing block untouched (retains `"not CC BY-SA-only"`, `NonCommercial`, all URLs).
- `tests/Python.Tests/test_doc_audit.py`: added `"docs/BUILDING.md"` to `AUDIT_MARKDOWN_FILES` (link/anchor audit now includes new guide) and added one new test method `test_building_guide_navigation_and_package_install_coverage` in `DocumentationLinkAndTargetAuditTests` verifying: `BUILDING.md` in audit list & exists with preset/offline content; root README `<= 100` lines and links all 6 guides; `PackageREADME.md` links `](docs/BUILDING.md)`; `packaging.cmake` installs `DIRECTORY docs/` with `PATTERN "*.md"` and does not exclude `BUILDING.md`.
- `docs/VALIDATION.md`: added `[BUILDING.md](BUILDING.md)` to Related guides and updated verified discovery count line from `Ran 131 tests` (`122` + `9`) to `Ran 132 tests` (`122` other + `10` doc audit tests) — verified exact against actual discovery run below.
- Unchanged verified files: `cmake/packaging.cmake` (`install(DIRECTORY docs/ ... FILES_MATCHING PATTERN "*.md" ... PATTERN "plans" EXCLUDE)` already installs `docs/BUILDING.md`; no extra install rule needed — confirmed by `cmake --install` check) and `tools/build_release_package.py` (left out of scope per contract; its `DOC_FILES` list is a minimum `REQUIRED_BINARY_FILES` check while zipping all staged files, so the new binary zip naturally includes `docs/BUILDING.md` — `70` members vs `69` prior). `docs/INTEGRATION.md` unchanged (all mapped details already present).

#### After State and Line Counts

- Root `README.md` after: **75 lines** (was **276**; **-201 lines, -72.83%**), LF endings, trailing LF, SHA-256 `88b1c5bc6c93584be2c5d9f0ee09bd0416946c876795c1b9186b7a11d25c7aec` (meets target approximately 100 lines or fewer; test asserts `<= 100`).
- New `docs/BUILDING.md`: **161 lines**, LF endings (dedicated build/dependency/offline/troubleshooting guide; cross-links rather than duplicating general manuals).
- Modified existing files line counts: `cmake/PackageREADME.md` 131 -> 132 lines; `docs/CATALOGS.md` 377 -> 377 (2 line substitutions); `docs/GENERATOR.md` 576 -> 576 (3 line substitutions); `docs/PERFORMANCE.md` 375 -> 376 (+1 cross-link line); `docs/VALIDATION.md` 532 -> 532 (Related guides link + count text updated in place); `tests/Python.Tests/test_doc_audit.py` 539 -> 563 (+24 lines). `git diff --numstat` non-README changes: `2 1` PackageREADME, `2 2` CATALOGS, `3 3` GENERATOR, `1 0` PERFORMANCE, `2 2` VALIDATION, `24 0` test_doc_audit; `git diff --check` clean.

| After range | Lines | New root README section |
|---|---:|---|
| 1–6 | 6 | `# TheStars` title and concise purpose intro |
| 7–12 | 6 | `## Current Status` |
| 13–18 | 6 | `## Features` |
| 19–24 | 6 | `## Requirements` |
| 25–38 | 14 | `## Quick Configure, Build, and Test` |
| 39–51 | 13 | `## Run TheStars Generator` |
| 52–62 | 11 | `## Documentation Index` |
| 63–69 | 7 | `## Repository Overview` |
| 70–75 | 6 | `## Licensing` |

#### Exact Verification Commands and Raw Results

All runs used `PYTHONDONTWRITEBYTECODE=1` / `python -B` and isolated `APPDATA` (and cleared `THESTARS_*` vars for native/CTest/package runs; smoke used explicit isolated smoke env vars inside temporary work dir). No intermittent failures occurred in this run.

| Check | Command / method | rc | Wall (s) | Exact result |
|---|---|---:|---:|---|
| Doc audit | `python -B tests/Python.Tests/test_doc_audit.py` | 0 | ~0.23 | `Ran 10 tests in 0.234s`, `OK` (9 -> 10 tests; link audit includes `docs/BUILDING.md`) |
| Full Python discovery | `PYTHONPATH=tools PYTHONDONTWRITEBYTECODE=1 python -B -m unittest discover -s tests/Python.Tests -p test_*.py` | 0 | 66.54 | `Ran 132 tests in 66.536s`, `OK` (matches `VALIDATION.md` updated count; 131 -> 132) |
| Whitespace check | `git diff --check` | 0 | <0.1 | Empty output (no whitespace errors) |
| Main Debug build | `cmake --build --preset windows-msvc-debug --parallel` | 0 | 12.02 | `warning C` = 0, compile errors = 0 |
| Main Release build | `cmake --build --preset windows-msvc-release --parallel` | 0 | 2.01 | `warning C` = 0, compile errors = 0 |
| Full CTest Debug | `ctest --preset windows-msvc-debug` (from repo root, isolated APPDATA) | 0 | 214.45 | `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) = 214.39 sec`, failed list = `[]`, isolated APPDATA files created = 0 |
| Full CTest Release | `ctest --preset windows-msvc-release` (from repo root, isolated APPDATA) | 0 | 102.40 | `100% tests passed, 0 tests failed out of 38`, `Total Test time (real) = 102.35 sec`, failed list = `[]`, isolated APPDATA files created = 0 |
| Temp install tree | `cmake --install build/windows-msvc --config Release --prefix <temp>/install_prefix` | 0 | 0.45 | `docs/BUILDING.md` installed = `True`, top-level `docs/*.md` count = 6, root `README.md` == `cmake/PackageREADME.md` bytes = `True`, license files present = `True` (no install rule change needed) |

Retained build/CTest logs: `build/readme-overview-audit/main_build_{Debug,Release}.log`, `main_ctest_{Debug,Release}.log`, `main_configure_offline.log` not applicable (no reconfigure needed for docs/Python test edit; cache preserved and verified exact), and summary JSON `build/readme-overview-audit/main_build_and_ctest.json`. Note `CMakeCache.txt` was backed up before builds and restored to exact original bytes and `mtime_ns` (`cmakeCacheRestoredExactAfterBuildAndTest=True`).

#### Package Build, Extracted Link Audit, and Runtime Sanity Results

Packages were built with `python -B tools/build_release_package.py --out-dir build/readme-overview-packages --build-dir build/windows-msvc --cmake <cmake.exe>` (builder `rc=0`, wall `6.05 s`, `thestars_c41_stage_*` leftovers = `[]`), never touching historical package directories. Sidecars `.sha256` and `SHA256SUMS.txt` re-verified (`sidecarsVerified=True`).

| Package artifact (new retained path) | SHA-256 | Size (bytes) | Members | `docs/BUILDING.md` in zip |
|---|---|---:|---:|---|
| `C:\Users\Matt\source\repos\TheStars\build\readme-overview-packages\TheStarsGenerator-0.1.0-win-x64.zip` | `d8eaf340cf7bd30f5e23ffdcf8fd49f968d792f99607500e5a02942a6bdc5b5e` | `63,127,593` | 70 | `True` |
| `C:\Users\Matt\source\repos\TheStars\build\readme-overview-packages\TheStars-0.1.0-source.zip` | `c5c44962fe5effcd13409d61dbb27ecbdeaaed0df3696d7c357e6596eb2ac50c` | `62,045,284` | 358 | `True` |

- Binary zip root `README.md` byte-identical to `cmake/PackageREADME.md`: `True` (links `](docs/BUILDING.md)`). Source zip path set: all `358` members (`357` non-active-flybywire tracked files at `6200b93` + 1 untracked new `docs/BUILDING.md` = `358`; 0 active `.flybywire` members) and **every member's bytes equal current working-tree file bytes** (`sourceZipWorkingTreeByteMismatches=[]`). Zip forbidden member violations: `0` binary, `0` source.
- Extracted binary package link audit (all `.md` files in extracted tree, `test_doc_audit.py` link/anchor rules and `PackageREADME` rules): **`11` md files, `130` links/anchors checked, `0` errors** (`ok=True`); `docs/BUILDING.md` present = `True`, its **`16` relative links** all resolved inside extracted binary package.
- Extracted source archive link audit: **`105` md files, `190` links/anchors checked, `0` errors** (`ok=True`); `docs/BUILDING.md` present = `True`, its `16` links all resolved.
- Working-tree root `README.md` link check: `18` relative links checked, `0` errors; `test_doc_audit.py` also validates all `AUDIT_MARKDOWN_FILES` links/anchors (including new `docs/BUILDING.md`) -> `0` errors.
- Extracted binary runtime sanity: `--version` `rc=0` exact `'TheStars Generator 0.1.0\n'` stderr `''` (isolated APPDATA files = `0`); `--smoke` `rc=0` exact `'smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n'` stderr `''` (`rendererRestoredBitExact=1`, `rotationFrameUploadsAdded=0`).
- Licenses on both extracted trees byte-identical to repo `LICENSE`/`DATA_LICENSE.txt`/`THIRD_PARTY_NOTICES.md` (`{'binary': True, 'source': True}`). Forbidden files on extracted trees **after** running exes = `0` binary / `0` source (`forbiddenAfterRuns`). Package summary verdict `allPackageChecksPass=True` (`build/readme-overview-audit/package_build_and_link_audit.json`).

#### Scope, Preservation, and Cleanup Verification

- Non-session git changes (`git status --porcelain --untracked-files=all` excluding this session folder) are **exactly**:
  - Modified (7): `README.md`, `cmake/PackageREADME.md`, `docs/CATALOGS.md`, `docs/GENERATOR.md`, `docs/PERFORMANCE.md`, `docs/VALIDATION.md`, `tests/Python.Tests/test_doc_audit.py`.
  - Untracked new (1): `docs/BUILDING.md`.
- Session artifacts: only existing files under `.flybywire/active/2026-12-26_Housekeeping_ReadmeOverview/` (contract/discovery/recommendations/GATES untouched; `PROGRESS_LOG.md` updated by this entry). No `IMPEDIMENTS.md` needed (no behavior change required).
- Forbidden diffs: `git diff --name-only HEAD -- include src shaders assets examples tools CMakeLists.txt CMakePresets.json cmake/packaging.cmake cmake/dependencies.cmake cmake/shaders.cmake` = `''` (empty — no runtime C++, public headers, HLSL, schemas, catalogs, assets, examples, tools, install rules, or CMake config changes). No public API/shared state changes, no new dependencies or language features.
- Prior retained artifacts: `3,205` protected `build/` files outside `windows-msvc` and our retained package/audit dirs verified after CTest, `c28` restore, package builds, and temp cleanup with **`0` SHA-256/size/`mtime_ns` mismatches, `0` missing, `0` extra** (post-temp-removal recheck in `final_post_cleanup_verification.json`). This covers `experiments/s1`–`s4` in `build/star-splat-ab/experiments/`, all prior `optimization-ab` and `star-splat-ab` package/audit dirs (`build/release`, `build/optimization-ab/final-packages`, `build/star-splat-ab/final-packages`), `build/benchmarks`, `build/c28-real-export` (restored from pre-CTest backup after full CTests so bytes and mtimes are exact), and other prior dirs.
- Real APPDATA preserved exactly: `session.json` and `settings.json` sha256/size/`mtime_ns` unchanged and directory listing `['session.json', 'settings.json']`; `C:\Users\Matt\Documents\TheStars` still absent (`realAppDataExact=True`).
- Temporary cleanup: temporary `build/readme_hk_work/` (scripts, manifests, backups, temp install prefix, extracted zips, smoke/benchmark/appdata scratch) **deleted entirely** (`workTempRemoved=True`); builder staging dirs `0` leftovers; `__pycache__`/`.pyc` not created (`python -B` / `PYTHONDONTWRITEBYTECODE=1` throughout — re-verified after this entry).

#### Retained Paths

- Session evidence log (this file): `.flybywire/active/2026-12-26_Housekeeping_ReadmeOverview/PROGRESS_LOG.md`.
- New rebuilt packages containing `docs/BUILDING.md` (retained, with `.sha256` sidecars and verified `SHA256SUMS.txt`):
  - Binary: `build/readme-overview-packages/TheStarsGenerator-0.1.0-win-x64.zip` (`d8eaf340cf7bd30f5e23ffdcf8fd49f968d792f99607500e5a02942a6bdc5b5e`)
  - Source: `build/readme-overview-packages/TheStars-0.1.0-source.zip` (`c5c44962fe5effcd13409d61dbb27ecbdeaaed0df3696d7c357e6596eb2ac50c`)
- Retained verification/audit evidence (small JSON summaries and full CTest/build logs): `build/readme-overview-audit/` (`before_manifest.json`, `main_build_and_ctest.json`, `main_build_Debug.log`, `main_build_Release.log`, `main_ctest_Debug.log`, `main_ctest_Release.log`, `package_build_and_link_audit.json`, `preservation_and_scope.json`, `final_post_cleanup_verification.json`).
- Preserved historical package sets (untouched, verified by protected manifest): `build/release/` (`TheStarsGenerator-0.1.0-win-x64.zip`, `TheStars-0.1.0-source.zip` and historical acceptance JSON), `build/optimization-ab/final-packages/` (`e0ef51f3...` / `3ce84126...`), and `build/star-splat-ab/final-packages/` (`e4a5a361...` / `666e0e9a...` from prior session audit). Source/audit git history preserved (`HEAD` `6200b93`).

#### Residual / Non-Blocking Notes

1. **Audit/verification deliverables uncommitted by instruction**: documentation, test, and session log changes are left uncommitted in the working tree per "Do not commit/push"; `GATES.md` left `PENDING` internally per freeze rule with verdicts recorded above for parent review.
2. **`tools/build_release_package.py` `DOC_FILES` constant (optional future tidy, out of scope here)**: that constant's `DOC_FILES` list still lists the original 5 guides (used only for its minimum `REQUIRED_BINARY_FILES` presence check); because the builder zips every file staged by `cmake --install` and `packaging.cmake` installs `docs/*.md`, `docs/BUILDING.md` **is** in the binary zip and passes all checks (`70` members). Adding `docs/BUILDING.md` to that list later would make the builder also explicitly require it, but was intentionally left untouched to honor frozen scope. Same for source archive member counts which naturally reflect current git working-tree tracked/untracked-nonignored files.
