# Building, Dependencies, and Build/Test Troubleshooting

This guide covers source-tree build requirements, CMake presets, machine-specific tool paths, offline dependency setup, target-specific builds, and build/test troubleshooting. It complements rather than replaces the dedicated reference guides:

- [Validation and verification entry points](VALIDATION.md) — full test suite inventory, retained evidence locations and protection rules, consumer/package verification procedures, and the Section 7 string audit.
- [Consumer integration guide](INTEGRATION.md) — external `find_package` integration, exported targets, `TheStars::Core` + `TheStars::D3D11` sample, and renderer API contracts.
- [Generator user guide](GENERATOR.md) — interactive window, CLI modes, controls, workflows, and troubleshooting.
- [Catalogs and tools](CATALOGS.md) and [catalog tools README](../tools/README.md) — `STRC` format, `TheStarsGenerate`, Python conversion/validation CLIs, and data licensing.
- [Performance and benchmarks](PERFORMANCE.md) — `TheStarsBenchmark` flags, bounds, matrices, measurement semantics, and report schema.

## 1. Detailed Requirements and Toolchain

- **OS / architecture**: Windows 10/11 x64 for `TheStarsGenerator` and the D3D11 renderer. The `TheStarsCore` target and domain logic use only the C++ standard library and are platform-independent.
- **Compiler / Visual Studio**: Visual Studio 18 2026 MSVC with C++20 (verified on this machine: MSVC `19.51.36248.0`, toolset `14.51.36231`). The supplied preset selects the `Visual Studio 18 2026` generator with architecture `x64`.
- **CMake**: CMake `3.28+` (preset schema version `6`, `cmakeMinimumRequired` `3.28.0`; verified CMake/CTest version `4.3.1-msvc1`). On this development machine CMake and CTest are bundled with Visual Studio and are **not** on `PATH` (paths in section 3.2).
- **Windows SDK and shader compiler (`fxc.exe`)**: Windows SDK `10.0.22621+` with `fxc.exe` (verified `10.0.26100.0` under `D:\Windows Kits\10`). Reusable HLSL in `shaders/` is compiled at build time by `cmake/shaders.cmake` using `fxc` flags `/nologo /WX /O3` for Shader Model 5.0 (`vs_5_0`, `ps_5_0`, etc.), with `/WX` warnings-as-errors. `cmake/shaders.cmake` finds `fxc.exe` via `find_program` on `PATH` first, then the Windows Kits registry `KitsRoot10` (`HKLM\SOFTWARE\Microsoft\Windows Kits\Installed Roots`) newest `bin/<version>/x64/fxc.exe`. Runtime execution does not need an HLSL compiler.
- **Python**: Python `3.11+` (verified `3.14.0`), standard library only for `tools/` and `tests/Python.Tests/`. No third-party Python packages are required.

## 2. CMake Presets and Targets

Presets are declared in `CMakePresets.json` (code span because that file is source-tree-only, not installed):

| Preset kind | Name | Details |
|---|---|---|
| Configure | `windows-msvc` | Generator `Visual Studio 18 2026`, `architecture = x64`, `binaryDir = ${sourceDir}/build/windows-msvc`, `BUILD_TESTING = ON`, `CMAKE_CXX_STANDARD = 20`, `CMAKE_CXX_STANDARD_REQUIRED = ON`, `CMAKE_CXX_EXTENSIONS = OFF` |
| Build | `windows-msvc-debug` | Uses configure preset `windows-msvc`, `configuration = Debug` |
| Build | `windows-msvc-release` | Uses configure preset `windows-msvc`, `configuration = Release` |
| Test | `windows-msvc-debug` | CTest preset for `Debug` with `outputOnFailure = true` |
| Test | `windows-msvc-release` | CTest preset for `Release` with `outputOnFailure = true` |

The supplied preset is a Visual Studio **multi-configuration** generator: Debug and Release binaries coexist under `build/windows-msvc/Debug/` and `build/windows-msvc/Release/` (test executables under `build/windows-msvc/tests/Debug/` and `.../tests/Release/`). When using explicit `cmake --build <dir>` instead of build presets, always pass `--config Debug` or `--config Release`.

Main targets (declared in root `CMakeLists.txt`):

- Static libraries: `TheStarsCore` (alias `TheStars::Core`), `TheStarsApplication` (`TheStars::Application`), `TheStarsInfrastructure` (`TheStars::Infrastructure`, source-tree-only, **not** exported in installed packages), `TheStarsD3D11` (`TheStars::D3D11`), and internal `TheStarsImGui`.
- Executables on Windows: `TheStarsGenerator`, `TheStarsGenerate`, `TheStarsBenchmark`, and `TheStarsMinimalD3D11` (built with `add_subdirectory(examples/MinimalD3D11)`; sample usage in [MinimalD3D11 README](../examples/MinimalD3D11/README.md)).
- Export scope and consumer targets: see [INTEGRATION.md](INTEGRATION.md). Release packages install `cmake/PackageREADME.md` as root `README.md` (link rules verified in [VALIDATION.md](VALIDATION.md)).

## 3. Configure, Build, and Test Commands

### 3.1 Standard presets (CMake and CTest on `PATH`)

Git Bash from repository root:

```bash
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
```

Release build and test presets:

```bash
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

Run full CTest presets from the **repository root**: CTest reads `CMakePresets.json` from the working directory unless `--test-dir` is used, so running `ctest --preset ...` from an unrelated directory fails with `Could not read presets` before running any tests.

### 3.2 Machine-specific Visual Studio bundled CMake paths

On this development machine CMake/CTest live inside Visual Studio Community (`C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\`). In Git Bash from repository root (same commands as `AGENTS.md`):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug
"$CTEST" --preset windows-msvc-debug
"$CMAKE" --build --preset windows-msvc-release
"$CTEST" --preset windows-msvc-release
```

From PowerShell or `cmd.exe`, call `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe` and `ctest.exe` from that directory directly with the same preset arguments. If CMake/CTest are on `PATH`, `cmake` and `ctest` with the same preset names are equivalent.

Bootstrap check after a Debug build:

```bash
./build/windows-msvc/Debug/TheStarsGenerator.exe --version
```

Expected stdout is `TheStars Generator 0.1.0` (exit `0`); CTest `Generator.Version` checks the same regex.

### 3.3 Target-specific builds and alternate build directories

Build only one target in the default build tree (useful for CLI-only checks that do not need the full generator UI link):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --build build/windows-msvc --config Release --target TheStarsBenchmark
"$CMAKE" --build build/windows-msvc --config Release --target TheStarsGenerate
```

Override the preset binary directory with `-B <dir>` to keep an experiment or single-purpose build separate from `build/windows-msvc` (with `-B`, outputs land under `<dir>/Release/` or `<dir>/Debug/`):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural
"$CMAKE" --build build/procedural --config Release --target TheStarsGenerate
```

On a networked machine the first configure into a new `-B` directory fetches the pinned `FetchContent` dependencies once into that directory's `_deps`. Use `-DFETCHCONTENT_BASE_DIR=<shared-dir>` to share one populated `_deps` cache across build trees, or offline source overrides from section 4. For full verification entry points, retained benchmark/evidence directories to avoid overwriting, and `ExportTests` notes, see [VALIDATION.md](VALIDATION.md) and [PERFORMANCE.md](PERFORMANCE.md).

### 3.4 Python tests and documentation audit

Full Python unit-test discovery (same command as CTest `Python.Smoke`, which sets `PYTHONPATH` to `<repo>/tools`):

```bash
PYTHONPATH=tools python -B -m unittest discover -s tests/Python.Tests -p test_*.py
```

Only the documentation/link/license/image audit suite (`test_doc_audit.py` adds `tools/` to `sys.path` itself, so it also runs standalone by file path; `tests/Python.Tests` has a dot in its name so run by path rather than dotted module name):

```bash
python -B tests/Python.Tests/test_doc_audit.py -v
```

Passing `-B` avoids writing `__pycache__`/`.pyc` files into the source tree.

## 4. Dependencies and Offline / Vendored Builds

Core (`TheStarsCore`) has no third-party dependencies. Pinned FetchContent dependencies are declared in `cmake/dependencies.cmake` and recorded in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md):

| Dependency | Version and immutable commit | Usage scope |
|---|---|---|
| `nlohmann/json` | `v3.12.0`, commit `55f93686c01528224f448c19128836e7df245f72` | Header-only include path used **privately** by `TheStarsInfrastructure` (`PUBLIC`/`PRIVATE` link lines never expose it on Core, Application, D3D11, or exported package targets). |
| Dear ImGui | `v1.93.1`, commit `1ddd7ee13d12cf2663ca175141e38398fab39711` | Built as internal static lib `TheStarsImGui` and linked **privately** to `TheStarsGenerator` only. Its DX11 vertex/pixel shader blobs are compiled at build time by `fxc` (`TheStarsImGuiShaders` custom target), so no runtime shader compiler is needed. |

Offline FetchContent options (pass on the `cmake --preset ...` configure command):

- `-DFETCHCONTENT_FULLY_DISCONNECTED=ON`: skips **all** FetchContent download and update steps. On a build tree whose `_deps` is not already populated, you must also provide the `FETCHCONTENT_SOURCE_DIR_*` override(s) or a populated `FETCHCONTENT_BASE_DIR`; otherwise configure fails because sources are missing.
- `-DFETCHCONTENT_UPDATES_DISCONNECTED=ON`: skips update steps for already-populated dependencies while still allowing initial download if needed (useful on online machines with pre-seeded caches).
- `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="<path>"`: use a local `nlohmann/json` checkout at commit `55f93686c01528224f448c19128836e7df245f72` containing `include/nlohmann/json.hpp` directly, without cloning.
- `-DFETCHCONTENT_SOURCE_DIR_IMGUI="<path>"`: use a local Dear ImGui checkout at commit `1ddd7ee13d12cf2663ca175141e38398fab39711` directly, without cloning.
- `-DFETCHCONTENT_BASE_DIR="<path>"`: point FetchContent at a shared `_deps` cache directory already populated with `nlohmann_json-src` and `imgui-src` (or reuse `<existing-build>/_deps/<name>-src` paths as the `FETCHCONTENT_SOURCE_DIR_*` values).

**Clean-tree Windows offline rule**: root `CMakeLists.txt` calls `thestars_acquire_nlohmann_json()` unconditionally and `thestars_acquire_imgui()` under `if(WIN32)` at configure time and always declares `TheStarsGenerator` on Windows, **even if you only build `--target TheStarsGenerate`**. Therefore a brand-new offline build directory on Windows must provide **both** local source overrides (or a populated `FETCHCONTENT_BASE_DIR`):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc -B build/procedural-offline \
  -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="C:/path/to/nlohmann-json" \
  -DFETCHCONTENT_SOURCE_DIR_IMGUI="C:/path/to/imgui" \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON
"$CMAKE" --build build/procedural-offline --config Release --target TheStarsGenerate
./build/procedural-offline/Release/TheStarsGenerate.exe assets/config/default.recipe.json build/user_procedural.bin --overwrite
python tools/validate_catalog.py build/user_procedural.bin
```

With `assets/config/default.recipe.json`, the last command's stdout line is `Generated 50000 stars to build/user_procedural.bin` and the validation output is `Validation passed: build/user_procedural.bin (50000 stars).` (writing into `build/` which already exists). If a build directory's `_deps` already contains populated `nlohmann_json-src` and `imgui-src`, `FETCHCONTENT_FULLY_DISCONNECTED=ON` alone also works. For `TheStarsGenerate` CLI flags, recipe schema, and offline examples, see [CATALOGS.md](CATALOGS.md) section 4 and [tools/README.md](../tools/README.md).

## 5. Build and Test Troubleshooting

- **`cmake` or `ctest` not found**: this machine does not put the VS-bundled CMake on `PATH`; use the full Git Bash paths in section 3.2 or add that `bin/` directory to your shell's `PATH`.
- **`fxc.exe` not found during configure** (`fxc.exe was not found on PATH or in Windows Kits bin directories`): install Windows SDK `10.0.22621+` or pass `-DTHESTARS_FXC_EXECUTABLE="D:/Windows Kits/10/bin/10.0.26100.0/x64/fxc.exe"` explicitly. When running `fxc.exe` manually from Git Bash with `/...` switches, use `export MSYS2_ARG_CONV_EXCL='*'` (or `-` switches) so MSYS does not convert `/WX` into a `C:/Program Files/Git/...` path; `fxc` supports `/WX` but rejects `/W0`–`/W4` and `/Wall`.
- **Configure tries to clone/download dependencies on an offline machine**: pass both `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` and `FETCHCONTENT_SOURCE_DIR_IMGUI` (or a populated `FETCHCONTENT_BASE_DIR`) together with `FETCHCONTENT_FULLY_DISCONNECTED=ON` as shown in section 4. A nlohmann-only override works offline only when ImGui sources are already present in that build tree's `_deps` or shared `FETCHCONTENT_BASE_DIR`.
- **CMake preset error `Could not read presets`**: run `ctest --preset ...` and `cmake --preset ...` from the repository root (or use `ctest --test-dir build/windows-msvc -C Debug --output-on-failure` from anywhere).
- **Benchmark or CLI overwrite refusal**: `TheStarsBenchmark` and `TheStarsGenerate` refuse to overwrite existing outputs unless `--overwrite` is passed (exit `1` or preserved file by design). Use fresh `--output-dir` paths under your own temp folder for verification runs so retained reports under `build/benchmarks/` and other evidence directories stay untouched; see [PERFORMANCE.md](PERFORMANCE.md) and [VALIDATION.md](VALIDATION.md).
- **`ExportTests` touches `build/c28-real-export/`**: full CTest exports the same byte-identical files there and advances their mtimes. That is expected test behavior, not a source or data change.
- **Occasional UI dialog timeout in `Generator.FolderDialogSmoke`**: native Win32 folder-dialog visibility automation can occasionally time out under load even though production rendering code is unaffected. Rerun the single test from the repository root with `"$CTEST" --preset windows-msvc-debug -R "^Generator.FolderDialogSmoke$" --output-on-failure` (or Release preset) to confirm before treating it as a regression.
- **`test_doc_audit.py` link or license failures**: run `python -B tests/Python.Tests/test_doc_audit.py -v` to see exact file, broken target, or anchor. Keep `docs/*.md` links relative to `docs/` and valid inside the installed binary package (which has `docs/`, `tools/README.md`, `examples/MinimalD3D11/README.md`, and root license/notice files, but no `AGENTS.md`, `cmake/`, or `.flybywire/`); refer to source-only paths such as `CMakeLists.txt` or `CMakePresets.json` in inline code spans instead of markdown links.
