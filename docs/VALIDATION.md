# Validation, Build/Test Entry Points, Retained Evidence, and String Inventory

This guide lists verified commands and entry points for building, testing, running minimal consumers, validating catalogs, running benchmarks, auditing links/strings/licenses, and checking retained verification evidence. It also contains the complete Section 7 string inventory required by AC28 and audited mechanically by `tests/Python.Tests/test_doc_audit.py`.

Related guides: [BUILDING.md](BUILDING.md), [INTEGRATION.md](INTEGRATION.md), [GENERATOR.md](GENERATOR.md), [CATALOGS.md](CATALOGS.md), [PERFORMANCE.md](PERFORMANCE.md), [README.md](../README.md), [tools/README.md](../tools/README.md), [MinimalD3D11 README](../examples/MinimalD3D11/README.md).

## 1. Requirements, Toolchain, and Presets

- **OS / arch**: Windows 10/11 x64 for generator and D3D11 renderer. Core domain logic is platform-independent C++ standard library.
- **Compiler / generator**: Visual Studio 18 2026 MSVC (verified `19.51.36248.0`, toolset `14.51.36231`) with C++20.
- **CMake**: `3.28+` (`CMakePresets.json` version `6`, `cmakeMinimumRequired` `3.28.0`). On this development machine CMake and CTest (`4.3.1-msvc1`) are bundled with Visual Studio and are **not** on `PATH`:
  - `cmake.exe`: `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`
  - `ctest.exe`: `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe`
  - In Git Bash use `CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"` and `CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"`.
- **Shader compiler**: `fxc.exe` from Windows SDK (`10.0.22621+`, verified `10.0.26100.0` at `D:\Windows Kits\10` on this machine). CMake discovers it via active toolchain/SDK paths; shader blobs are compiled at build time with `fxc` (reusable `shaders/` HLSL SM 5.0 source also available).
- **Python**: `3.11+` (`3.14.0` verified), standard library only for `tools/` and `tests/Python.Tests/`.
- **Pinned dependencies via CMake FetchContent**:
  - `nlohmann_json` pinned commit `55f93686c01528224f448c19128836e7df245f72` (`v3.12.0`), private to `TheStarsInfrastructure`.
  - `imgui` pinned commit `1ddd7ee13d12cf2663ca175141e38398fab39711` (`v1.93.1`), private to `TheStarsGenerator`.
  - Offline / vendored clean-tree configure needs BOTH source dirs if the build tree has not already populated `_deps`:
    ```bash
    cmake --preset windows-msvc -B <build-dir> \
      -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
      -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="<path-to-nlohmann-json-at-pinned-commit>" \
      -DFETCHCONTENT_SOURCE_DIR_IMGUI="<path-to-imgui-at-pinned-commit>"
    ```
    (`FETCHCONTENT_SOURCE_DIR_*` variable names uppercase by FetchContent convention — `nlohmann_json` -> `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON`, `imgui` -> `FETCHCONTENT_SOURCE_DIR_IMGUI`; root `CMakeLists.txt` calls `thestars_acquire_nlohmann_json()` and on Windows `thestars_acquire_imgui()` unconditionally at configure time.)
- **Git Bash flag quirk**: when passing MSVC-style `/fsanitize=address` or `/WX` flags in CMake variables from Git Bash, set `MSYS2_ARG_CONV_EXCL='*'` for configure command so MSYS does not convert `/fsanitize=...` into `C:/Program Files/Git/...` path. (`fxc.exe` manual invocations should use `-WX` or `MSYS2_ARG_CONV_EXCL='*'` because `fxc` rejects `/W0`-`/W4` — verified during build environment audit.)

### 1.1 Presets (`CMakePresets.json`)

| Preset kind | Name | Details |
|---|---|---|
| Configure | `windows-msvc` | Generator `Visual Studio 18 2026`, architecture `x64`, `binaryDir = ${sourceDir}/build/windows-msvc`, `BUILD_TESTING = ON`, `CMAKE_CXX_STANDARD = 20`, `CMAKE_CXX_STANDARD_REQUIRED = ON`, `CMAKE_CXX_EXTENSIONS = OFF` |
| Build | `windows-msvc-debug` | Configure preset `windows-msvc`, `configuration = Debug` |
| Build | `windows-msvc-release` | Configure preset `windows-msvc`, `configuration = Release` |
| Test | `windows-msvc-debug` | CTest preset (`configuration = Debug`, `outputOnFailure = true`) |
| Test | `windows-msvc-release` | CTest preset (`configuration = Release`, `outputOnFailure = true`) |

## 2. Standard Configure, Build, and Test Commands

With CMake/CTest on `PATH` (standard README commands):
```bash
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

On this machine with VS18 bundled CMake paths (Git Bash from repository root):
```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug
"$CTEST" --preset windows-msvc-debug
"$CMAKE" --build --preset windows-msvc-release
"$CTEST" --preset windows-msvc-release
```

Expected results:
- Builds exit `0` with `0` errors (warnings policy per target `/W4 /permissive- /EHsc`; verify `warning C` count is `0` in clean build logs).
- CTest list count: `38` tests (`ctest --preset windows-msvc-debug -N` or `ctest --test-dir build/windows-msvc -C Debug -N` -> `Total Tests: 38`). C40 adds `0` CTest entries: its audit test `tests/Python.Tests/test_doc_audit.py` runs inside existing CTest `Python.Smoke` (`tests/CMakeLists.txt:176-186`, `PYTHONPATH` set to `${PROJECT_SOURCE_DIR}/tools` by CMake test environment, `python -m unittest discover -s tests/Python.Tests -p test_*.py`).
- CTest suite names (`tests/CMakeLists.txt`): `Generator.Version`, shell smoke (`Generator...` smoke check at `tests/CMakeLists.txt:160`), folder dialog smoke (`tests/FolderDialogSmoke.py` test around `:168`), `Python.Smoke`, `Core.<name>` tests (`Core.Tests/*.cpp` glob), `Infrastructure.<name>` tests (D3D11 glob and Infrastructure tests incl `D3D11GpuTimerTests`, `D3D11NativeSafetyTests`, `D3D11RendererTests`, `D3D11ResourceTests`, `D3D11CubemapTests`, `UiContractTests`, `GeneratorViewTests`, etc.), `Application.<name>` tests (`ExportTests`, `BenchmarkRunnerTests`, presenter tests, etc.), `CLI.TheStarsGenerate`, `CLI.TheStarsBenchmark` (timeout `600` s), and `TheStarsMinimalD3D11` render validation test if registered (`tests/CMakeLists.txt` — inspect exact test names with `ctest -N` on your tree). For exact enumerated names run `"$CTEST" --test-dir build/windows-msvc -C Debug -N` and list all 38.
- Bootstrap scenario: `./build/windows-msvc/Debug/TheStarsGenerator.exe --version` -> stdout exact `TheStars Generator 0.1.0` and exit `0` (`CTest` test `Generator.Version` checks `TheStars Generator 0\.1\.0` regex).

**Running standalone Python unit tests directly** (Git Bash from repository root, no CMake needed for pure Python audit, though native CTest tests need built binaries):

Verified count: `Ran 132 tests` (`OK`, exit `0`) in full discovery — `122` pre-existing Python tests plus `10` tests in `test_doc_audit.py` (9 original C40 audit tests plus 1 `BUILDING.md` navigation/install audit).
```bash
PYTHONPATH=tools python -m unittest discover -s tests/Python.Tests -p test_*.py -v
```
For only the C40 doc/string/license/image audit suite (note directory `tests/Python.Tests` contains a dot in its folder name, so run by file path rather than dotted module name):
```bash
python tests/Python.Tests/test_doc_audit.py -v
```
(`test_doc_audit.py` adds `tools/` to `sys.path` itself so it runs standalone from repository root or any working directory, and is also discovered automatically by `python -m unittest discover -s tests/Python.Tests -p test_*.py` under CTest `Python.Smoke`.)

**Caution — `ExportTests` retained output directory**: full native CTest includes `Application` export tests (`tests/Application.Tests/ExportTests.cpp:782`) that export 7 byte-identical files into `<repo>/build/c28-real-export/` during CTest. Their content stays byte-identical, but their file mtimes advance. Other protected retained directories (`build/benchmarks`, `build/generator-validation`, `build/renderer-validation`, `build/native-audit`) are not written by C40 verification runs; benchmark commands in this guide default to explicit temp `--output-dir`s for verification.

## 3. MinimalD3D11 Build and Clean-Directory Runs

Full guide: [examples/MinimalD3D11/README.md](../examples/MinimalD3D11/README.md).

Build from repository root (clean build tree works identically):
```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug --target TheStarsMinimalD3D11
"$CMAKE" --build --preset windows-msvc-release --target TheStarsMinimalD3D11
```

Run from repository root (CWD-relative default paths work only from repo root):
```bash
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe assets/catalogs/RealSky.bin build/minimal-example/RealSky.bmp
```

Clean arbitrary working directory run (explicit input/output paths; verified in C40 by executing from a fresh temp CWD):
```bash
REPO_ROOT="$(pwd)"
TMP_DIR="$(mktemp -d)"
(cd "$TMP_DIR" && "$REPO_ROOT/build/windows-msvc/Release/TheStarsMinimalD3D11.exe" \
  "$REPO_ROOT/assets/catalogs/RealSky.bin" "$TMP_DIR/real.bmp")
rm -rf "$TMP_DIR"
```
Expected stdout starts with `RESULT input=... driver=... width=1920 height=1080 stars=109400 heroes=492 origin=0 ... countsValid=1 stateRestored=1 ... bmpBytes=8294454` and exit `0`, stderr empty. Expanded catalogs produce `stars=250000` or `stars=400000` and print an extra `Expanded catalog license:` line.

## 4. Catalog Conversion, Validation, and Procedural Generation Verification

All verification outputs below use disposable `build/doc_verify_*` or temp paths and remove them after running — never modify bundled `.bin` inputs:

```bash
# Validate all 3 bundled/expanded STRC binaries (writes nothing):
python tools/validate_catalog.py assets/catalogs/RealSky.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_250k.bin
python tools/validate_catalog.py assets/catalogs/hyg_v42_tycho2_400k.bin

# Convert bundled expanded CSV.gz limited to brightest 5000 and validate:
python tools/convert_hyg.py --input assets/data/hyg_v42_tycho2_400k.csv.gz --output build/doc_verify_5000.bin --limit 5000 --name "Doc Verify 5000"
python tools/validate_catalog.py build/doc_verify_5000.bin
rm -f build/doc_verify_5000.bin

# Convert synthetic CSV fixture limit 2:
python tools/convert_hyg.py --input tests/data/synthetic_stars.csv --output build/doc_verify_synth2.bin --limit 2
python tools/validate_catalog.py build/doc_verify_synth2.bin
rm -f build/doc_verify_synth2.bin
```
Expected validator success format: `Validation passed: <exact path arg> (<count> stars).` exit `0`.

Native `TheStarsGenerate` (build-tree path `<build>/<Config>/TheStarsGenerate.exe` or installed `<prefix>/bin/TheStarsGenerate.exe`):
```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build build/windows-msvc --config Release --target TheStarsGenerate
./build/windows-msvc/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/doc_verify_recipe.bin
python tools/validate_catalog.py build/doc_verify_recipe.bin
rm -f build/doc_verify_recipe.bin
```
Expected two output lines:
```text
Generated 50000 stars to build/doc_verify_recipe.bin
Validation passed: build/doc_verify_recipe.bin (50000 stars).
```
Without `--overwrite` on an existing output file, `TheStarsGenerate` exits `1` and leaves the existing file unchanged (`Output file already exists (pass --overwrite to replace): ...` on stderr). Overwrite tests in C40 use temp files only. Full schema/options/exit codes in [CATALOGS.md](CATALOGS.md#4-native-procedural-generator-cli-thestarsgenerate) and [tools/README.md](../tools/README.md).

## 5. Generator Controls, Smoke, and Final Documentation Images

### 5.1 Generator smoke and version

```bash
./build/windows-msvc/Debug/TheStarsGenerator.exe --version
./build/windows-msvc/Release/TheStarsGenerator.exe --version

TMP_SMOKE="$(mktemp -d)"
THESTARS_SMOKE_APPDATA_DIR="$TMP_SMOKE/appdata" \
THESTARS_PREVIEW_BMP_PATH="$TMP_SMOKE/preview.bmp" \
THESTARS_SMOKE_METRICS_PATH="$TMP_SMOKE/metrics.json" \
  ./build/windows-msvc/Release/TheStarsGenerator.exe --smoke
rc=$?
ls "$TMP_SMOKE"   # expected: appdata (dir with TheStars/settings.json & session.json), preview.bmp, metrics.json
rm -rf "$TMP_SMOKE"
echo "rc=$rc"
```
Expected stdout exact single line (and `rc=0`, stderr empty):
```text
smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1
```

Full CTest also runs deterministic shell smoke (`tests/CMakeLists.txt` generated Python script with pass-1 metrics, pass-2 etc.), folder picker smoke (`tests/FolderDialogSmoke.py` via `SHBrowseForFolderW` automation or smoke hook — check `FolderDialogSmoke.py` purpose: verifies visible folder dialog script smoke gate), and full interactive presenter/smoke assertions embedded in `--smoke` (`async*` metrics, `unsaved*` review metrics, export rotation/overwrite checks — listed in `tests/CMakeLists.txt` smoke script and `GENERATOR.md` §1.3).

### 5.2 Interactive control exercise during C40 verification

In C40 verification, the real generator is launched with isolated temporary `APPDATA` and CWD (real user `%APPDATA%\TheStars` folder never touched and verified unchanged by SHA-256/size/`mtime_ns`), DPI awareness set to per-monitor v2, and controlled via Win32 `ctypes` input (`SetCursorPos`/`mouse_event` or window messages) with `PrintWindow(PW_RENDERFULLCONTENT)` client captures. Documented controls exercised and evidenced in `IMPEDIMENTS.md`:
- Real-sky default rendering with Starfield panel visible (`109400` stars, `Legacy` `0.5 px` fresh default, read-only protection checkbox checked + `Unlock for Editing` button present).
- `Performance` tab click: live `Catalog Stars 109400`, valid `Resolution`, `Frame Time`/`Frames Per Second`, `GPU Total`/pass rows on hardware or WARP (values driver-dependent), `GPU Timings` checkbox checked, `Reset Statistics` button click -> statistics reset then next frames repopulate `FrameSequence`/counts.
- `Export` tab click: `Output Folder`, face size combo, `PNG` format combo, `Include Generation Recipe` checkbox, `Export Cubemap` button visible (export itself not run into user folders — tested only against temp output dirs in CTest/export tests).
- `Help` menu and About dialog behavior documented in [GENERATOR.md](GENERATOR.md) and verified via source/test contracts (and C40 UI exercise where modal actions are non-destructive).

### 5.3 Final documentation PNG images (real generator captures)

The final images in `docs/images/` are actual captures of the 0.1.0 Release `TheStarsGenerator` rendering bundled real-sky `RealSky.bin` (no synthetic sky presented as real — DESIGN_SPEC §8 asset rule). Each is an exact `1600 x 900` pure client-area capture taken via Win32 `PrintWindow(PW_RENDERFULLCONTENT)` into a full-window bitmap cropped to exact client origin (`ClientToScreen` minus window origin, offset `(8, 31)` physical pixels) and `GetClientRect` dimensions (`1600 x 900`, excluding non-client title bar) on a live running process and encoded as lossless RGB truecolor PNG (`color type 2`, filter `0`):

- `docs/images/starfield-view.png` — Starfield tab with bundled `RealSky.bin` real sky and default render settings (`Legacy` `0.5 px` PSF kernel sigma). This 0.1.0 capture predates the neutral-orientation asset and shows its former KSP-aligned rotation; current builds default to catalog rotation `(0, 0, 0)`.
- `docs/images/performance-view.png` — Performance tab after frames have run so frame/GPU values are populated.
- `docs/images/export-view.png` — Export tab with default `1024` face size, `PNG` format, and `Include Generation Recipe` default checkbox state.

Audit checks in `test_doc_audit.py` (`LicenseAndImageAuditTests.test_final_documentation_images_valid_pngs_and_referenced`): exact set of 3 PNG files in `docs/images/` (no stray temp PNGs left behind), valid PNG signature and IHDR `1600 x 900` dimensions, non-trivial file size (`> 10000` bytes), and each referenced by relative image link in `docs/GENERATOR.md`. All three PNGs are also visually inspected via image viewer tool (`ReadMediaFile`) during C40 and raw SHA-256/size/visual results recorded in `IMPEDIMENTS.md` and the table below (filled from final captured files):

| Image file | Bytes | Dimensions (IHDR) | SHA-256 | Visual inspection result |
|---|---:|---|---|---|
| `docs/images/starfield-view.png` | `125,205` | `1600 x 900` | `686ef88a1d525c41abff41a9e0f478fffee0f8ce0dd52280fddcffd8fdd0bb43` | Starfield tab selected; active catalog `HYG v42 Full Catalog (Real Sky)`; Display Name `HYG v42 Full Catalog (Real Sky)`, Filename `RealSky.bin`; Save disabled; New / Save As...; checked Read-Only Protection; Unlock for Editing; Delete Catalog disabled; Open Folder; catalog list `[RO]` rows; Rendering section Legacy (pixels) Star Softness 0.50, Exposure 3.00, Bloom Threshold 8.00, Bloom Intensity 1.00, Soft HDR Bloom Mode, ACES Tonemapping; real-sky point stars on black; bottom-left toast and bottom status bar text `Loaded HYG v42 Full Catalog (Real Sky) (109400 stars).` No synthetic catalog; no modal overlay. |
| `docs/images/performance-view.png` | `98,002` | `1600 x 900` | `cc32c028f2a68bfcd8f1ff8ed05777068fdd52a1f44fcd0d3e906648ef1d29ae` | Performance tab selected; rows Catalog Stars 109400, Visible Stars 12448, Resolution 1600 x 900, Frame Time 16.83 ms, Frames Per Second 59.4, GPU Total 1.57 ms, Star Splat 0.67 ms, Bloom Prefilter 0.05 ms, Horizontal Blur 0.47 ms, Vertical Blur 0.15 ms, Upscale 0.10 ms, Composite 0.11 ms (all 6 SoftHdr pass rows valid); no CPU Generation row (none generated); GPU Timings checkbox checked; Reset Statistics button; real sky behind panel; status bar visible at bottom. Values are live local captures, not guaranteed constants. Historical pre-fold capture (E1 folded `Upscale` into `SoftComposite`; current builds show 5 active SoftHdr pass rows with `Upscale` invalid and not drawn). |
| `docs/images/export-view.png` | `89,416` | `1600 x 900` | `7def9325feabbac1c6471a5ec529e92b362d034ff3f24ebe944c9a6a8202e9e4` | Export tab selected (Export tab header highlighted); heading Export Cubemap; Output Folder label and resolved default path text; Open Folder button; Face Size combo showing 1024; File Format combo showing PNG; Include Generation Recipe checkbox checked; Export Settings subheading; Export Cubemap button enabled; real sky behind panel and bottom status bar visible. No files exported by capture session. |

## 6. Benchmark, Native Safety, and Retained Evidence Verification Entry Points

### 6.1 Benchmark smoke and full commands

Full CLI flags, schema, and reference table in [PERFORMANCE.md](PERFORMANCE.md) and [tools/README.md](../tools/README.md#native-gpu-benchmark-cli-thestarsbenchmark). To run documented smoke and full modes **without touching retained `build/benchmarks`**, pass fresh temp output directories and no `--overwrite` (or `--overwrite` inside your own temp dir):

```bash
SMOKE_DIR="$(mktemp -d)/bench-smoke"
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --driver hardware --output-dir "$SMOKE_DIR"
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --driver warp --output-dir "$SMOKE_DIR-warp"

FULL_DIR="$(mktemp -d)/bench-full"
./build/windows-msvc/Release/TheStarsBenchmark.exe --full --driver hardware --output-dir "$FULL_DIR"
```
Expected on clean success (exit `0`, stderr empty):
- Hardware smoke: stdout `TheStarsBenchmark complete: mode=smoke scenarios=16/16 referenceGrade=0 outputDir=<SMOKE_DIR>`; `benchmark_report.json` has `complete = true`, `referenceGrade = false`, `mode = "smoke"`, `completedScenarioCount = 16`, `expectedScenarioCount = 16`, `scenarios` length `16` (resolutions `1920x1080` and `3840x2160`, catalogs `proc50k` and `bundled400k`, defaults `warmupFrames = 3`, `measuredFrames = 12`).
- WARP smoke: same `complete = true`, `referenceGrade = false`, `driverRequest = "warp"`, `isHardware = false` in `environment`, default `warmupFrames = 2`, `measuredFrames = 6`.
- Full hardware Release run: `mode = "full"`, `complete = true`, `referenceGrade = true` (only when non-Debug Release, `--driver hardware`, all `32` scenarios complete with target frame/GPU counts and pass masks complete), `scenarios` length `32`, `completedScenarioCount = 32`.

Canonical retained-evidence refresh commands (write to `build/benchmarks` and `build/benchmarks/smoke` — only run when deliberately updating C38 evidence with `--overwrite`):
```bash
./build/windows-msvc/Release/TheStarsBenchmark.exe --smoke --output-dir build/benchmarks/smoke --overwrite
./build/windows-msvc/Release/TheStarsBenchmark.exe --full --driver hardware --output-dir build/benchmarks --overwrite
```

### 6.2 Focused native suites and C39 audit

Focused CTest subsets (after build):
```bash
CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"
"$CTEST" --test-dir build/windows-msvc -C Debug -R "D3D11NativeSafetyTests|D3D11GpuTimerTests|D3D11RendererTests|UiContractTests|GeneratorViewTests" --output-on-failure
```
Or run executables directly (working directory can be a clean temp folder — native test binaries use no CWD files):
- `build/windows-msvc/Debug/tests/D3D11NativeSafetyTests.exe` and `Release/tests/D3D11NativeSafetyTests.exe` — C39 fault-injection/allocation/state/COM-ref/debug-layer audit (`checks=171`, `matrixRows=42`, expected `failures=0 matrixRowsFailed=0`, exit `0`). Prints `AUDIT_MATRIX|...` lines on stdout and `IQ_RAW_MSG` raw debug-layer messages on stderr.
- `D3D11GpuTimerTests.exe` (`tests/D3D11GpuTimerTests.exe` under `Debug/`/`Release/` subfolders — exact path `build/windows-msvc/tests/Debug/D3D11GpuTimerTests.exe` and `.../Release/...`): timer query ring/dedup/deferred/timing-on-off pixel parity tests (`checks=275 failures=0`).

## 7. Retained Prior-Artifact Locations and Protection Rules

These build-tree artifacts are retained evidence from prior chunks. They live under ignored `build/` paths (not tracked in git), so `test_doc_audit.py` intentionally **does not** require them on a fresh checkout; C40 one-off preservation verification hashes and compares them before and after all C40 work (raw results in `IMPEDIMENTS.md`):

| Path | Content / origin | Protection requirement |
|---|---|---|
| `build/benchmarks/` (4 root report files) and `build/benchmarks/smoke/` (4 smoke report files) | C38 AMD reference full run (`32/32`, `referenceGrade = true`, generated UTC `2026-12-25T22:37:32Z`, `AMD Radeon RX 6750 XT`) and hardware smoke (`16` scenarios, `complete = true`, `referenceGrade = false`) | Preserve byte-identical and `mtime_ns`-identical in C40. Run C40 benchmark checks into temp `--output-dir` paths only. |
| `build/native-audit/native-audit-report.json` | C39 retained native-audit JSON (`44,617` bytes, `proposedM11Verdict = "PASS"`, Debug and Release matrix `42/42` PASS, `0` invalid) | Preserve byte-identical and mtime-identical in C40. |
| `build/generator-validation/` (`performance-tab.png`, `preview.bmp`, `validation-report.json`) | Prior C34 and C37 generator validation evidence (`performance-tab.png` is historical C37 Performance panel crop `29,796` bytes — distinct from new full-window `docs/images/*.png`) | Preserve byte-identical and mtime-identical in C40; never overwrite when capturing `docs/images`. |
| `build/c28-real-export/` (7 files: `HYG v42 Full Catalog (Real Sky).recipe.json` and six face PNGs `..._PX.png`, `..._NX.png`, `..._PY.png`, `..._NY.png`, `..._PZ.png`, `..._NZ.png` with base `HYG v42 Full Catalog (Real Sky)` — exact base filename contains spaces) | C28 six-face real-sky export + recipe | Content is rewritten byte-identically by `ExportTests` during full CTest (`ExportTests.cpp:782`); content sha256 stays identical. C40 restores original `mtime_ns` via `os.utime` after all CTest runs and verifies protected checks `0` mismatches. |
| `build/renderer-validation/` (3 BMPs + `validation-report.json`) | C22 `MinimalD3D11` validation outputs (`RealSky.bmp`, `hyg_v42_tycho2_250k.bmp`, `hyg_v42_tycho2_400k.bmp`, each `8,294,454` bytes) | Preserve byte-identical and mtime-identical; C40 `MinimalD3D11` runs write to temp output paths, never these paths. |
| `assets/catalogs/*.bin` (3 binaries) and `assets/data/*` notices/gzip | Bundled and expanded catalog data + verbatim source notices | Never modified by C40. SHA-256 pinned tests verify notices and determinism. |
| Real user `%APPDATA%/TheStars/` (`settings.json` and `session.json` inside the user's roaming app-data folder) | Real developer user state | Never read for writing or overwritten: all generator/smoke runs set isolated `APPDATA` (and `THESTARS_SMOKE_APPDATA_DIR` for `--smoke`) and temp CWD. Verified before/after via SHA-256/size/`mtime_ns`. Unchanged baseline values across C40 and C41: `session.json` sha256 `722093347ca75b9aa1e6d8722d257dde447800c25d52082b6defba5c0c40fbe2` size `1651` `mtime_ns=1798224615848274900`; `settings.json` sha256 `bbd0e9602e736af4b8d0f4e5ec406f9dffe132a232a0b6794d8811529292c43a` size `370` `mtime_ns=1798224615841785800`. |

Also preserved across C40 and C41: historical frozen workflow gate/progress/map records in the source repository's workflow session directory (source-only workflow files, not shipped in release packages) plus `DESIGN_SPEC.md` and `IMPLEMENTATION_PLAN.md` finished reference documents. Full raw verification evidence is appended to the session evidence log in the source workflow directory.

## 8. Release Package, Install Tree, and Clean External Consumer

### 8.1 Verified clean-directory external `find_package` consumer procedure

Documented sample files (`CMakeLists.txt` and `main.cpp` in [INTEGRATION.md](INTEGRATION.md) §2) are mechanically extracted from fenced code blocks in `INTEGRATION.md` during C40 verification and built in a **clean temporary source/build directory pair** against a fresh `cmake --install` prefix, then executed from a **separate clean empty working directory**:

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
# 1. Build and install Release into a clean temp prefix (example paths):
"$CMAKE" --install build/windows-msvc --config Release --prefix "<temp-install-prefix>"

# 2. Extract the two fenced blocks from docs/INTEGRATION.md into <clean-src>/CMakeLists.txt and <clean-src>/main.cpp,
#    then configure and build against <temp-install-prefix>:
"$CMAKE" -S "<clean-src>" -B "<clean-build>" -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH="<temp-install-prefix>"
"$CMAKE" --build "<clean-build>" --config Release

# 3. Run from a separate clean CWD (any empty folder):
(cd "<separate-clean-cwd>" && "<clean-build>/Release/external_consumer.exe")
```
Expected exit `0`, stderr empty, and exact deterministic stdout line `EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144
` (verified in clean external run). C40 verification also confirms:
- Installed header count (`21` under `<prefix>/include/TheStars/{Core,D3D11}`).
- Exported imported targets in `lib/cmake/TheStars/TheStarsTargets.cmake` (`TheStars::Core`, `TheStars::Application`, `TheStars::D3D11`, `TheStars::TheStarsGenerator`) and `INTERFACE_LINK_LIBRARIES` values (`Core` none, `Application` `"TheStars::Core"`, `D3D11` `"TheStars::Core;d3d11;dxgi"`).
- `TheStars::Infrastructure` NOT in exported targets and `nlohmann/json` / ImGui include paths not leaked into exported interface include dirs/link libs.
- Notices `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md` present in `<temp-install-prefix>` root and containing both data licenses and full ImGui/nlohmann MIT texts.

### 8.2 Final C41 release package layout and clean-extracted verification

C41 completes `cmake/packaging.cmake`, package-specific `README.md`, deterministic local release archives, and clean extracted package verification for AC26, AC27, and M12. (Historical C40 install-tree audit found `14` relative link occurrences / `11` unique target paths unresolved in installed source `README.md` because `docs/` was not installed; that C40 measurement is superseded by the C41 layout below.)

| Package property | Final C41 value and verification method |
|---|---|
| Archive name and wrapper | `build/release/TheStarsGenerator-0.1.0-win-x64.zip` contains one top-level wrapper folder `TheStarsGenerator-0.1.0-win-x64/` (the package root `<package-root>`). Deterministic `zipfile` output from `tools/build_release_package.py` (sorted member names, fixed timestamp `2026-12-25 00:00:00`, `ZIP_DEFLATED` level 9); byte-identical SHA-256 across independent staging rebuilds. |
| Install / package tree | `<package-root>/bin/{TheStarsGenerator.exe,TheStarsGenerate.exe,TheStarsBenchmark.exe}`, `lib/{TheStarsCore.lib,TheStarsApplication.lib,TheStarsD3D11.lib}` + `lib/cmake/TheStars/*` (`TheStars::Core`, `TheStars::Application`, `TheStars::D3D11`, `TheStars::TheStarsGenerator` exported; `TheStars::Infrastructure` deliberately **not** exported), `include/` (21 public headers), `assets/` (all catalogs, config, expanded `.csv.gz`, verbatim notices — byte-identical SHA-256 to source `assets/`), `docs/` (5 guides + `docs/images/` 3 real PNGs; `docs/plans` and `.gitkeep` excluded), `examples/MinimalD3D11/` (3 files), `tools/` (`*.py` and `README.md`; `__pycache__`, native `benchmark/` sources, and `build_release_package.py` excluded), and root `README.md` (from `cmake/PackageREADME.md`), `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, `CHANGELOG.md`. This C41 layout supersedes the older 6-entry flat zip list in design §1.4 per accepted `IMP-C41` rulings. |
| Package README links and paths | Root `README.md` in install prefix and binary ZIP is `cmake/PackageREADME.md`. Every relative Markdown link and `#anchor` in every `.md` file inside the extracted package resolves inside `<package-root>` (0 broken links/anchors, 0 links to `.flybywire`/`.git`/absolute drive paths, 0 developer-profile machine-local path strings in package text files). Source `README.md` is kept unchanged in the source tree (its source links also pass source-tree audit). |
| Expanded NonCommercial data | Included **deliberately** with byte-identical asset bytes (`hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`, `hyg_v42_tycho2_400k.csv.gz`) and all verbatim notices. Prominent NonCommercial banner at top of package `README.md` plus `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, `CATALOGS.md`, and `GENERATOR.md`. Combined data is explicitly stated to be **not CC BY-SA-only**. |
| Executables from clean extracted ZIP | Run from external temp CWD with isolated external `APPDATA` / `THESTARS_SMOKE_APPDATA_DIR`: `bin/TheStarsGenerator.exe --version` and `--smoke` (`rc=0`, exact lines; smoke session `activeCatalogPath` points to `<package-root>/assets/catalogs/RealSky.bin`); `bin/TheStarsBenchmark.exe --version`, `--smoke` (16 scenarios into external `--output-dir`) and `--full --driver hardware` (32 scenarios, `referenceGrade=true`); `bin/TheStarsGenerate.exe assets/config/default.recipe.json <external-out.bin>` -> `python tools/validate_catalog.py <external-out.bin>` round-trip, `--overwrite` refusal, and bad-arg usage exit `2` check. |
| Package-runnable Python tools | Python 3.11+ stdlib `tools/convert_hyg.py` converts package `assets/data/hyg_v42_tycho2_400k.csv.gz` with `--limit 500` to an external temp `.bin` and `tools/validate_catalog.py` validates it (`rc=0`) — no `tests/` or network needed. |
| License audit (AC27 source + binary) | Source tree, Release install prefix, and final extracted binary ZIP all carry `LICENSE` (MIT), `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md` (full Dear ImGui and nlohmann/json MIT license bodies, both pins, Cinematic Shaders MIT credit), and `assets/data` Tycho-2 notices; canonical CC BY-SA 4.0 and CC BY-NC 3.0 IGO URLs verified; `0` positive HYG-only license claims for combined data. |
| Milestone M12 | `M12` requires `C40`–`C41` complete and all 28 acceptance criteria (`AC1`–`AC28`) passing. C41 builds the 28-row evidence matrix from clean offline source-archive Debug/Release CTest results, install/external consumer runs, and clean extracted package checks; lead reviews and applies final `PROGRESS_LOG.md` / `CHUNK_MAP.md` closure. |

Exact C41 extracted-package verification commands (run from a clean external working directory with `<extract-base>` pointing outside any source checkout; binary executables are self-contained and need no Python, while the Python CLI checks need Python 3.11+ on `PATH`):

```bash
unzip -q build/release/TheStarsGenerator-0.1.0-win-x64.zip -d "<extract-base>"
PKG="<extract-base>/TheStarsGenerator-0.1.0-win-x64"
OUT="$(mktemp -d)"

(cd "$OUT" && "$PKG/bin/TheStarsGenerator.exe" --version)
(cd "$OUT" && THESTARS_SMOKE_APPDATA_DIR="$OUT/smoke_appdata" \
  THESTARS_PREVIEW_BMP_PATH="$OUT/preview.bmp" \
  THESTARS_SMOKE_METRICS_PATH="$OUT/metrics.json" \
  "$PKG/bin/TheStarsGenerator.exe" --smoke)

(cd "$OUT" && "$PKG/bin/TheStarsBenchmark.exe" --version)
(cd "$OUT" && "$PKG/bin/TheStarsBenchmark.exe" --smoke --driver hardware --output-dir "$OUT/bench_smoke")

cp "$PKG/assets/config/default.recipe.json" "$OUT/recipe.json"
(cd "$OUT" && "$PKG/bin/TheStarsGenerate.exe" "$OUT/recipe.json" "$OUT/generated.bin")
(cd "$OUT" && python "$PKG/tools/validate_catalog.py" "$OUT/generated.bin")
(cd "$OUT" && python "$PKG/tools/convert_hyg.py" \
  --input "$PKG/assets/data/hyg_v42_tycho2_400k.csv.gz" \
  --output "$OUT/expanded500.bin" --limit 500 --name "Extracted Expanded Smoke")
(cd "$OUT" && python "$PKG/tools/validate_catalog.py" "$OUT/expanded500.bin")

(cd "$OUT" && "$PKG/bin/TheStarsBenchmark.exe" --full --driver hardware --output-dir "$OUT/bench_full")
rm -rf "$OUT"
```

For an external `find_package` consumer against the extracted ZIP, use the §8.1 steps 2–3 with `-DCMAKE_PREFIX_PATH="<package-root>"` (skip step 1 since `<package-root>` is already the installed tree). Expected external consumer stdout remains exact `EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144` with exit `0`. Full measured C41 outputs, SHA-256 hashes, and the AC1–AC28 matrix are recorded in `build/release/TheStarsGenerator-0.1.0-win-x64-acceptance.json` (local build output; retained beside the ZIP).

## Section 7 string inventory and audit

Requirement (`DESIGN_SPEC.md` AC28 and `CHUNK_C40_CONTRACT.md:42`): every approved Section 7 string ID is defined **exactly once** and **referenced or explicitly reserved** with reason and owner (AC28 wording: "defined exactly once and referenced or explicitly marked reserved for CLI/future error paths"; C40 contract: "defined once and referenced or explicitly reserved with a reason/owner").

### Inventory definition and verification rules

Source of truth for the mechanical audit is `tests/Python.Tests/test_doc_audit.py` (`expected_table_rows()` used both to generate this table and to compare it verbatim on every CTest `Python.Smoke` run):

1. **Definition uniqueness and exact text**:
   - Section 7 source table (`DESIGN_SPEC.md` §7.1 = `145` IDs and §7.2 = `39` IDs -> `184` unique IDs, `0` duplicates in spec).
   - `src/Infrastructure/Generator/UiStrings.cpp` array `kUiStrings` contains exactly `184` entries, `0` duplicate IDs, same ID order as Section 7, and exact English string bytes matching Section 7 table cells for all `184` IDs (including trailing space in `catalog.readOnlyPrefix` value `"[RO] "`). `UiStrings.h` `inline constexpr std::size_t UiStringCount = 184;`.
   - Independent C++ coverage: `tests/Infrastructure.Tests/UiContractTests.cpp` `TestStringInventory()` (`static_assert(UiStringCount == 184U)` and `kExpectedStrings` table with exact per-row `strcmp` checks, unique ID set, canonical `FindUiString` pointer equality, `0` starfield toggle strings).
2. **Status classification buckets (mutually exclusive, exhaustive over all 184 IDs)**:
   - **`used-runtime-id`** (`160` IDs): literal `"<id>"` string appears in at least one `src/` source file outside `UiStrings.cpp`/`UiStrings.h` — e.g. passed to `TextOf`, `UiText`, `FindUiString`, `ReplaceToken` label bindings, descriptor `UiStringId` (`src/Core/Catalog/SettingDescriptor.cpp` descriptor label IDs are string literals in `src/`), or presenter `StatusStringId_`/`AddNotification` string IDs. These are referenced by string ID in runtime code. Table lists up to 3 concrete referencing file paths (plus `+N more` count when more).
   - **`used-cli-constant`** (`16` IDs): ID literal itself is not looked up in C++ `UiStrings`, but its exact English text is bound by a named Python constant actively used in Python CLI help text or output formatting — test imports the module and asserts constant value **equals** the exact Section 7 English text and constant name occurs at least twice in the `.py` file (definition + use site). Owners and exact constant names listed per row:
     - `7` `converter.*` help strings -> `tools/convert_hyg.py` `HELP_DESCRIPTION`/`HELP_INPUT`/`HELP_OUTPUT`/`HELP_NAME`/`HELP_LIMIT`/`HELP_STRICT`/`HELP_OVERWRITE` (`:51-57`, used at `:93-100` `argparse` parser/help options).
     - `2` `validator.*` help strings -> `tools/validate_catalog.py` `DESCRIPTION`/`HELP_INPUT` (`:17-18`, used at `:38,41`).
     - `7` CLI report/error message strings -> `tools/thestars/reports.py` `MSG_*` constants (`:9-15`, used in `format_*` helpers `:30-70` and called by `convert_hyg.py`/`validate_catalog.py`).
   - **`reserved`** (`8` IDs): not referenced by string ID in `src/` and not bound as a Python CLI text constant. Each has an explicit non-empty `reason` and `owner` in `RESERVED_STRINGS` in `test_doc_audit.py` (reproduced verbatim in table below). Reasons reference the actual runtime mechanism used instead (wide window title literal, `common.cancel`, raw `Error.Message`, `common.cancel` dismiss-only button, no `Retry`/`Recreate` buttons). No reserved ID is silently treated as active UI text — generator docs above document exact visible text paths instead.

Additional mechanical checks in `test_doc_audit.py`:
- No unknown literal ID arguments to `TextOf("...")`, `FindUiString("...")`, or `UiText("...")` anywhere in `src/` (every literal argument must be one of the 184 Section 7 IDs).
- `SettingDescriptor` inventory (`44` rows parsed from `SettingDescriptor.cpp` `kSettingDescriptors` block): exactly `2` descriptors have empty `UiStringId` (`generation.algorithmVersion` and `camera.verticalFov`), exactly `1` uses alias `UiStringId` `"export.format"` (handled specially in `UiContractTests.cpp` — view label uses Section 7 ID `export.fileFormat` directly via `TextOf("export.fileFormat")`), and the remaining `41` `UiStringId` values all exist as Section 7 string IDs. String IDs are distinct from descriptor IDs (`generation.count` descriptor label uses string ID `generation.size`, `generation.mainSequenceStrength` uses label string ID `generation.mainSequence`, etc.).
- Status counts enforced in test: `used-runtime-id == 160`, `used-cli-constant == 16`, `reserved == 8`, total `184`, `unclassified == 0`.
- Full 184-row Markdown table below is generated from `expected_table_rows()` and verified cell-for-cell equal to it by `test_doc_audit.py` on every run — so docs cannot drift from the mechanical string audit without failing `Python.Smoke` / CTest.

<!-- STRING_INVENTORY_TABLE_START -->
| # | String ID | English text | Status | Binding / reason | Owner / location |
|---:|---|---|---|---|---|
| 1 | `app.title` | TheStars Generator | reserved | Window title text is supplied by wide literal kWindowTitle (L"TheStars Generator") and ProductName rather than an ID lookup; English text equals table text. | Generator Win32 shell (Win32Window.cpp) |
| 2 | `menu.file` | File | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 3 | `menu.view` | View | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 4 | `menu.export` | Export | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 5 | `menu.help` | Help | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 6 | `file.loadCatalog` | Load Catalog... | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 7 | `file.saveCatalog` | Save Catalog | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 8 | `file.saveCatalogAs` | Save Catalog As... | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 9 | `file.loadRecipe` | Load Generation Recipe... | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 10 | `file.saveRecipe` | Save Generation Recipe... | used-runtime-id | Literal ID referenced in `src/Composition.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 11 | `file.exit` | Exit | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 12 | `view.showUi` | Show UI | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 13 | `view.resetView` | Reset View | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 14 | `export.open` | Export Cubemap Faces... | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 15 | `help.documentation` | Documentation | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 16 | `help.about` | About TheStars | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 17 | `tab.starfield` | Starfield | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 18 | `tab.export` | Export | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 19 | `tab.performance` | Performance | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 20 | `section.catalog` | Star Catalog | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 21 | `catalog.active` | Active Catalog | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 22 | `catalog.none` | (None) | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 23 | `catalog.readOnly` | Read-Only Protection | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 24 | `catalog.readOnlyPrefix` | [RO]  | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 25 | `catalog.save` | Save | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 26 | `catalog.new` | New | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 27 | `catalog.saveAs` | Save As... | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 28 | `catalog.openFolder` | Open Folder | used-runtime-id | Literal ID referenced in `src/Composition.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 29 | `catalog.delete` | Delete Catalog | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 30 | `catalog.saveAsTitle` | Save Catalog As | used-runtime-id | Literal ID referenced in `src/Composition.cpp` | Runtime UI / settings code (`src/`) |
| 31 | `catalog.fileName` | Filename | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 32 | `catalog.displayName` | Display Name | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 33 | `catalog.defaultFileName` | MyStarfield | used-runtime-id | Literal ID referenced in `src/Composition.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 34 | `catalog.defaultDisplayName` | My Starfield | reserved | Default display-name text My Starfield is unused at runtime; procedural generation sets DisplayName to Procedural Sky and Save As uses active DisplayName or MyStarfield (catalog.defaultFileName). Held for future binding or retirement. | Generator catalog presenter (GeneratorPresenter.cpp) |
| 35 | `catalog.load` | Load | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 36 | `catalog.cancel` | Cancel | reserved | Reserved Cancel label for catalog panels; dialog cancel buttons use common.cancel and the catalog list uses a Load button only. Not referenced by string ID in src/. | Generator ImGui view (ImGuiGeneratorView.cpp) |
| 37 | `catalog.unlock` | Unlock for Editing | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 38 | `section.rendering` | RENDERING | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 39 | `render.exposure` | Exposure | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Rendering/RenderSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 40 | `render.exposureTip` | Exposure in EV stops. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 41 | `render.starSoftness` | Star Softness | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 42 | `render.starSoftnessTip` | Gaussian angular sigma in arcminutes, or legacy sigma in pixels. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 43 | `render.starSizeMode` | Star Size Mode | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Rendering/RenderSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 44 | `render.sizeAngular` | Angular (arcminutes) | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 45 | `render.sizeLegacy` | Legacy (pixels) | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 46 | `render.bloomThreshold` | Bloom Threshold | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Rendering/RenderSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 47 | `render.bloomThresholdTip` | HDR values above this threshold contribute to bloom. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 48 | `render.bloomIntensity` | Bloom Intensity | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Rendering/RenderSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 49 | `render.bloomIntensityTip` | Bloom contribution strength. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 50 | `render.bloomMode` | Bloom Mode | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Rendering/RenderSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 51 | `render.bloomClassic` | Classic (Spiky) | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 52 | `render.bloomSoft` | Soft HDR | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 53 | `render.toneMapping` | Tonemapping | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Rendering/RenderSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 54 | `render.off` | Off | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 55 | `render.aces` | ACES | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 56 | `render.outputTransform` | Output Transform | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Rendering/RenderSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 57 | `render.linear` | Linear | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 58 | `render.srgb` | sRGB | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 59 | `render.extinction` | Atmospheric Extinction Preview | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 60 | `render.extinctionTip` | Manual preview multiplier; no atmosphere is simulated. Off disables the effect. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 61 | `render.dimming` | Glare / Planetary Dimming Preview | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 62 | `render.dimmingTip` | Manual preview multiplier; no sun or planet is simulated. Off disables the effect. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 63 | `section.catalogRotation` | CATALOG ROTATION | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 64 | `render.rotationX` | Rotation X (Tilt) | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 65 | `render.rotationY` | Rotation Y (Yaw) | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 66 | `render.rotationZ` | Rotation Z (Roll) | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 67 | `render.rotationTip` | Align catalog directions with the renderer's coordinate system. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 68 | `section.mainGeneration` | MAIN GENERATION | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 69 | `generation.seed` | Catalog Seed | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 70 | `generation.seedTip` | Random seed for deterministic star placement. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 71 | `generation.randomizeSeed` | Randomize Seed | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 72 | `generation.size` | Catalog Size | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 73 | `generation.sizeTip` | Number of stars to generate. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 74 | `generation.minMagnitude` | Min Magnitude | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 75 | `generation.maxMagnitude` | Max Magnitude | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 76 | `generation.magnitudeTip` | Apparent visual magnitude; lower values are brighter. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 77 | `generation.heroCount` | Hero Star Count | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 78 | `generation.heroCountTip` | Number of prominent bright stars. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 79 | `generation.mainSequence` | Main Sequence Strength | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 80 | `generation.mainSequenceTip` | 0.0=Unconstrained, 1.0=Strict magnitude/temperature correlation. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 81 | `generation.redGiant` | Red Giant Frequency | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 82 | `generation.redGiantTip` | Frequency of red-giant stars from 0 (none) to 1 (maximum). | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 83 | `generation.colorSaturation` | Color Saturation | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 84 | `generation.colorSaturationTip` | 0.5=Realistic, 1.0=Natural, 2.0=Vivid, 4.0=Hyper-saturated. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 85 | `generation.generate` | Generate Catalog | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 86 | `generation.generating` | Generating... | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Composition.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 87 | `generation.cancel` | Cancel | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 88 | `section.advancedGeneration` | ADVANCED GENERATION | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 89 | `generation.magnitudeBias` | Brightness Distribution | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 90 | `generation.magnitudeBiasTip` | Controls the distribution of apparent visual magnitudes. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 91 | `generation.populationBias` | Stellar Population | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 92 | `generation.populationBiasTip` | Shift toward older/red or younger/blue stars. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 93 | `generation.clustering` | Star Clustering | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 94 | `generation.clusteringTip` | Strength of hierarchical spatial clustering. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 95 | `section.galacticStructure` | GALACTIC STRUCTURE | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 96 | `generation.discFlatness` | Disc Flatness | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 97 | `generation.discFalloff` | Disc Falloff | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 98 | `generation.bandBoost` | Band Boost | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 99 | `generation.bandSharpness` | Band Sharpness | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 100 | `generation.bulgeIntensity` | Bulge Intensity | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 101 | `generation.bulgeWidth` | Bulge Width | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 102 | `generation.bulgeHeight` | Bulge Height | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 103 | `generation.bulgeSoftness` | Bulge Softness | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 104 | `generation.bulgeNoiseScale` | Bulge Noise Scale | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 105 | `generation.bulgeNoiseStrength` | Bulge Noise Strength | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Core/Generation/GenerationSettingsValidator.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+2 more) | Runtime UI / settings code (`src/`) |
| 106 | `generation.galacticTip` | Controls deterministic galactic distribution and shape. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 107 | `export.title` | Export Cubemap | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 108 | `export.outputFolder` | Output Folder | used-runtime-id | Literal ID referenced in `src/Application/Settings/ApplicationSettingsValidator.cpp`, `src/Composition.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+1 more) | Runtime UI / settings code (`src/`) |
| 109 | `export.faceSize` | Face Size | used-runtime-id | Literal ID referenced in `src/Application/Settings/ApplicationSettingsValidator.cpp`, `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` (+1 more) | Runtime UI / settings code (`src/`) |
| 110 | `export.fileFormat` | File Format | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 111 | `export.png` | PNG | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 112 | `export.includeRecipe` | Include Generation Recipe | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp`, `src/Infrastructure/Persistence/JsonSettingsRepository.cpp` | Runtime UI / settings code (`src/`) |
| 113 | `export.settings` | Export Settings | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 114 | `export.start` | Export Cubemap | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 115 | `export.exporting` | Exporting... | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 116 | `performance.cpuGeneration` | CPU Generation | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 117 | `performance.frameTime` | Frame Time | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 118 | `performance.gpuTotal` | GPU Total | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 119 | `performance.starSplat` | Star Splat | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 120 | `performance.bloomPrefilter` | Bloom Prefilter | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 121 | `performance.horizontalBlur` | Horizontal Blur | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 122 | `performance.verticalBlur` | Vertical Blur | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 123 | `performance.upscale` | Upscale | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 124 | `performance.composite` | Composite | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 125 | `performance.catalogStars` | Catalog Stars | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 126 | `performance.visibleStars` | Visible Stars | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 127 | `performance.resolution` | Resolution | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 128 | `performance.fps` | Frames Per Second | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 129 | `performance.gpuTimings` | GPU Timings | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp`, `src/Infrastructure/Persistence/JsonSettingsRepository.cpp` | Runtime UI / settings code (`src/`) |
| 130 | `performance.reset` | Reset Statistics | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 131 | `settings.vsync` | Vsync | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 132 | `settings.uiScale` | UI Scale | used-runtime-id | Literal ID referenced in `src/Core/Catalog/SettingDescriptor.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 133 | `about.title` | About TheStars | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 134 | `about.version` | Version {version} | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 135 | `about.projectLink` | Project repository | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 136 | `about.licenses` | View licenses and attribution | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 137 | `converter.description` | Convert an HYG v42 CSV file to a TheStars STRC catalog. | used-cli-constant | Exact text in constant `HELP_DESCRIPTION` used by `tools/convert_hyg.py` | Python CLI (`tools/convert_hyg.py`, `convert_hyg.HELP_DESCRIPTION`) |
| 138 | `converter.input` | Input HYG v42 CSV path. | used-cli-constant | Exact text in constant `HELP_INPUT` used by `tools/convert_hyg.py` | Python CLI (`tools/convert_hyg.py`, `convert_hyg.HELP_INPUT`) |
| 139 | `converter.output` | Output catalog path. | used-cli-constant | Exact text in constant `HELP_OUTPUT` used by `tools/convert_hyg.py` | Python CLI (`tools/convert_hyg.py`, `convert_hyg.HELP_OUTPUT`) |
| 140 | `converter.name` | Catalog display name. | used-cli-constant | Exact text in constant `HELP_NAME` used by `tools/convert_hyg.py` | Python CLI (`tools/convert_hyg.py`, `convert_hyg.HELP_NAME`) |
| 141 | `converter.limit` | Keep only the brightest N stars; 0 keeps all valid stars. | used-cli-constant | Exact text in constant `HELP_LIMIT` used by `tools/convert_hyg.py` | Python CLI (`tools/convert_hyg.py`, `convert_hyg.HELP_LIMIT`) |
| 142 | `converter.strict` | Fail on the first invalid input row. | used-cli-constant | Exact text in constant `HELP_STRICT` used by `tools/convert_hyg.py` | Python CLI (`tools/convert_hyg.py`, `convert_hyg.HELP_STRICT`) |
| 143 | `converter.overwrite` | Replace an existing output file. | used-cli-constant | Exact text in constant `HELP_OVERWRITE` used by `tools/convert_hyg.py` | Python CLI (`tools/convert_hyg.py`, `convert_hyg.HELP_OVERWRITE`) |
| 144 | `validator.description` | Validate a TheStars or legacy STRC catalog. | used-cli-constant | Exact text in constant `DESCRIPTION` used by `tools/validate_catalog.py` | Python CLI (`tools/validate_catalog.py`, `validate_catalog.DESCRIPTION`) |
| 145 | `validator.input` | Input catalog path. | used-cli-constant | Exact text in constant `HELP_INPUT` used by `tools/validate_catalog.py` | Python CLI (`tools/validate_catalog.py`, `validate_catalog.HELP_INPUT`) |
| 146 | `status.ready` | Ready | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 147 | `status.noCatalog` | No catalog loaded | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Application/Generator/GeneratorPresenter.h`, `src/Application/Generator/GeneratorViewState.h` | Runtime UI / settings code (`src/`) |
| 148 | `status.emptyCatalog` | Empty catalog | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 149 | `status.loadingCatalog` | Loading catalog... | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 150 | `status.savingCatalog` | Saving catalog... | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 151 | `status.generationPending` | Generation settings changed. Generate to apply them. | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 152 | `status.catalogLoaded` | Loaded {name} ({count} stars). | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 153 | `status.catalogSaved` | Catalog saved to {path}. | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 154 | `status.recipeSaved` | Generation recipe saved to {path}. | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 155 | `status.generationComplete` | Generated {count} stars in {milliseconds} ms. | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Composition.cpp` | Runtime UI / settings code (`src/`) |
| 156 | `status.generationCancelled` | Generation cancelled. | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Composition.cpp` | Runtime UI / settings code (`src/`) |
| 157 | `status.exportProgress` | Exporting face {current} of 6: {face}. | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 158 | `status.exportComplete` | Exported six cubemap faces to {path}. | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 159 | `confirm.unlock` | Unlock {name} for editing? Changes affect the saved catalog only when you save. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 160 | `confirm.delete` | Delete {name}? This permanently deletes the catalog file. | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 161 | `confirm.overwrite` | Overwrite existing files? | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 162 | `common.overwrite` | Overwrite | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 163 | `common.cancel` | Cancel | used-runtime-id | Literal ID referenced in `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 164 | `error.invalidSettings` | Invalid settings: {details} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp`, `src/Infrastructure/Generator/ImGuiGeneratorView.cpp` | Runtime UI / settings code (`src/`) |
| 165 | `error.csvRow` | CSV row {line}: {error} | used-cli-constant | Exact text in constant `MSG_CSV_ROW` used by `tools/thestars/reports.py` | Python CLI (`tools/thestars/reports.py`, `thestars.reports.MSG_CSV_ROW`) |
| 166 | `error.csvEmpty` | No valid stars were found in {path}. | used-cli-constant | Exact text in constant `MSG_CSV_EMPTY` used by `tools/thestars/reports.py` | Python CLI (`tools/thestars/reports.py`, `thestars.reports.MSG_CSV_EMPTY`) |
| 167 | `error.unsupportedCatalog` | Unsupported catalog version {version} in {path}. | reserved | Reserved {version}/{path} unsupported-version message template; STRC reader emits specific Message text (STRC version must be 4, 5, or 6) and Python codec emits 'unsupported STRC version ...', and error modal displays Error.Message directly. | Catalog load error reporting (StrcReader / UI error modal) |
| 168 | `error.malformedCatalog` | Catalog {path} is malformed or truncated: {error} | reserved | Reserved {path}/{error} malformed-catalog wrapper template; STRC reader and validator produce specific field-scoped Error.Message strings displayed directly by error modal rather than formatting this template. | Catalog load error reporting (StrcReader / UI error modal) |
| 169 | `error.catalogLoad` | Failed to load catalog {path}: {error} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 170 | `error.catalogSave` | Failed to save catalog {path}: {error} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 171 | `error.recipeLoad` | Failed to load generation recipe {path}: {error} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 172 | `error.recipeSave` | Failed to save generation recipe {path}: {error} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 173 | `error.settings` | Settings could not be read or saved: {error} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 174 | `error.realSkyMissing` | The bundled real-sky catalog is missing. Restore assets/catalogs/RealSky.bin or create a procedural catalog. | used-runtime-id | Literal ID referenced in `src/Composition.cpp` | Runtime UI / settings code (`src/`) |
| 175 | `error.exportInvalid` | Export cannot start: {details} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 176 | `error.exportFailed` | Export failed for face {face}: {error} | used-runtime-id | Literal ID referenced in `src/Application/Generator/GeneratorPresenter.cpp` | Runtime UI / settings code (`src/`) |
| 177 | `error.deviceRemoved` | The graphics device was removed. Recreate the renderer before continuing. | reserved | Reserved device-removed banner message; runtime surfaces renderer Error.Message (for example device-removed state message) directly through LastError in error modal instead of this ID. | Device-loss UI presentation (GeneratorPresenter / ImGuiGeneratorView) |
| 178 | `error.recreateRenderer` | Recreate Renderer | reserved | Reserved button label for future in-generator renderer recreation action; current error modal has only a dismiss button labeled common.cancel and renderer recreation is caller-directed in C++ or via app restart. | Generator recovery UX (ImGuiGeneratorView.cpp / Composition.cpp) |
| 179 | `common.retry` | Retry | reserved | Reserved generic retry button label for future retry actions; current error modal has only a dismiss button labeled common.cancel and generation retry uses Generate Catalog. | Generator error dialog UI (ImGuiGeneratorView.cpp) |
| 180 | `cli.conversionSummary` | Converted {accepted} stars; skipped {rejected} rows. | used-cli-constant | Exact text in constant `MSG_CONVERSION_SUMMARY` used by `tools/thestars/reports.py` | Python CLI (`tools/thestars/reports.py`, `thestars.reports.MSG_CONVERSION_SUMMARY`) |
| 181 | `cli.catalogWritten` | Wrote {path} ({count} stars). | used-cli-constant | Exact text in constant `MSG_CATALOG_WRITTEN` used by `tools/thestars/reports.py` | Python CLI (`tools/thestars/reports.py`, `thestars.reports.MSG_CATALOG_WRITTEN`) |
| 182 | `cli.validationPassed` | Validation passed: {path} ({count} stars). | used-cli-constant | Exact text in constant `MSG_VALIDATION_PASSED` used by `tools/thestars/reports.py` | Python CLI (`tools/thestars/reports.py`, `thestars.reports.MSG_VALIDATION_PASSED`) |
| 183 | `cli.validationFailed` | Validation failed: {path}: {error} | used-cli-constant | Exact text in constant `MSG_VALIDATION_FAILED` used by `tools/thestars/reports.py` | Python CLI (`tools/thestars/reports.py`, `thestars.reports.MSG_VALIDATION_FAILED`) |
| 184 | `cli.outputExists` | Output exists: {path}. Use --overwrite to replace it. | used-cli-constant | Exact text in constant `MSG_OUTPUT_EXISTS` used by `tools/thestars/reports.py` | Python CLI (`tools/thestars/reports.py`, `thestars.reports.MSG_OUTPUT_EXISTS`) |
<!-- STRING_INVENTORY_TABLE_END -->
