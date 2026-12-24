# Project Skeleton — TheStars

## Created Structure

```text
TheStars/
├── AGENTS.md
├── README.md
├── LICENSE
├── DATA_LICENSE.txt
├── THIRD_PARTY_NOTICES.md
├── CHANGELOG.md
├── CMakeLists.txt
├── CMakePresets.json
├── .gitignore
├── .gitattributes
├── cmake/
│   ├── dependencies.cmake
│   ├── TheStarsConfig.cmake.in
│   └── packaging.cmake
├── include/TheStars/
│   ├── Core/
│   └── D3D11/
├── src/
│   ├── main.cpp
│   ├── AppConfig.h
│   ├── Composition.cpp
│   ├── Composition.h
│   ├── Core/README.md
│   ├── Application/README.md
│   └── Infrastructure/README.md
├── assets/
│   ├── catalogs/
│   ├── config/
│   ├── data/
│   └── templates/
├── shaders/
├── tools/
│   ├── README.md
│   └── thestars/__init__.py
├── tests/
│   ├── CMakeLists.txt
│   ├── Core.Tests/
│   ├── Application.Tests/
│   ├── Infrastructure.Tests/
│   ├── Python.Tests/test_smoke.py
│   └── data/
├── docs/
│   ├── plans/
│   └── images/
└── .flybywire/
    ├── active/
    ├── finished/
    ├── archive/
    ├── knowledge/ENVIRONMENT.md
    └── indices/master_index.md
```

Empty future-content directories use `.gitkeep`. Packaging rules exclude those placeholders.

## Bootstrap Files

| File | Purpose |
|---|---|
| `CMakeLists.txt` | Defines `TheStarsCore`, `TheStarsApplication`, `TheStarsD3D11`, and `TheStarsGenerator` targets with enforced C++20 |
| `CMakePresets.json` | Provides Windows MSVC configure, Debug/Release build, and Debug/Release test presets |
| `cmake/dependencies.cmake` | Pins Dear ImGui `v1.93.1` and nlohmann/json `v3.12.0` without fetching them during bootstrap |
| `cmake/packaging.cmake` | Installs headers/assets/notices, executable, CMake package config, and exported targets |
| `cmake/TheStarsConfig.cmake.in` | Loads exported TheStars CMake targets for consumers |
| `src/AppConfig.h` | Defines product/version constants and immutable application configuration |
| `src/Composition.h/.cpp` | Establishes the dependency-injection root and creates application configuration |
| `src/main.cpp` | Provides the G1 entry point and `--version` scenario |
| `src/Core/README.md` | Defines Core ownership and dependency restrictions |
| `src/Application/README.md` | Defines Application ownership and dependency direction |
| `src/Infrastructure/README.md` | Defines Infrastructure ownership and target isolation |
| `tests/CMakeLists.txt` | Registers executable output and Python import smoke tests |
| `tests/Python.Tests/test_smoke.py` | Verifies the Python package imports through the configured environment |
| `tools/thestars/__init__.py` | Establishes the catalog-tools Python package |
| `README.md` | Documents purpose, current status, requirements, build/test commands, layout, and licensing |
| `AGENTS.md` | Documents workflow, architecture, commits, layout, and verified build/test commands |
| `LICENSE` | MIT license for original code |
| `DATA_LICENSE.txt` | CC BY-SA 4.0 HYG data attribution and share-alike notice |
| `THIRD_PARTY_NOTICES.md` | Source, data, dependency, and font credits |
| `CHANGELOG.md` | Starts the curated release history |
| `.flybywire/knowledge/ENVIRONMENT.md` | Caches shell, toolchain, presets, and runtime verification commands |

## Target Boundaries

- `TheStars::Core` is an interface target during bootstrap and exposes only the public include directory and C++20 requirement.
- `TheStarsApplication` depends on Core only and becomes a concrete target in later milestones.
- `TheStars::D3D11` is an interface target during bootstrap, links Core plus system D3D11, and has no generator dependency.
- `TheStarsGenerator` builds the entry point and composition root with MSVC warnings enabled.
- Future feature files are specified in `IMPLEMENTATION_PLAN.md`; only G1 smoke behavior is implemented in the skeleton.

## Verification Performed

- Visual Studio 18 2026 configure preset: passed.
- Debug compile with MSVC 19.51 and `/W4 /permissive- /EHsc`: passed.
- CTest `Generator.Version`: passed.
- CTest `Python.Smoke`: passed.
- Direct `./build/windows-msvc/Debug/TheStarsGenerator.exe --version`: printed `TheStars Generator 0.1.0`.
- Debug install to `build/install-smoke`: passed.
- Installed executable `--version`: printed `TheStars Generator 0.1.0`.
- `.gitkeep` exclusion from installed headers/assets: passed.
- `git diff --check`: passed before bootstrap documentation was written.

Build and install outputs are under ignored `build/`. Python bytecode caches created by smoke tests are removed after verification.
