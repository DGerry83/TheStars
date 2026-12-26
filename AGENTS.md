# Agent Instructions — TheStars

## Project Overview

- **Purpose**: A reusable C++ and HLSL library for rendering real-sky and procedurally generated star catalogs, accompanied by conversion tools and a standalone DirectX/Dear ImGui generator.
- **Source implementation**: `C:\Users\Matt\source\repos\CinematicShaders`; treat it as read-only unless the user explicitly requests changes there.
- **Project root**: `C:\Users\Matt\source\repos\TheStars`
- **Primary remote**: `https://github.com/DGerry83/TheStars`
- **Default branch**: `main`
- **Approved design**: `.flybywire/finished/2026-12-24_DesignSpec_TheStars/DESIGN_SPEC.md`
- **Implementation plan**: `.flybywire/finished/2026-12-24_NewProject_TheStars/IMPLEMENTATION_PLAN.md`

## Repository Layout

- `include/TheStars/` — public Core and D3D11 headers.
- `src/Core/` — domain logic with no external dependencies.
- `src/Application/` — use cases and abstractions depending on Core only.
- `src/Infrastructure/` — file formats, rendering, export, UI, and platform code.
- `shaders/` — reusable HLSL source.
- `tools/` — standard-library Python conversion and validation tools.
- `assets/` — catalogs, configuration, data, and templates.
- `tests/` — native, Python, golden-data, and rendering verification.
- `docs/` — integration and user documentation.
- `.flybywire/active/` — in-flight workflow sessions.

## Workflow Entry Point

- Start every task with the FlyByWire router at `C:\Users\Matt\source\repos\FlyByWire\versions\v3\Router.md`.
- Follow `CORE_PROTOCOLS.md` and only the workflow selected by the router.
- Keep workflow artifacts under `.flybywire/` using its taxonomy and `YYYY-MM-DD_[Type]_[Description]` session names.
- Read `.flybywire/knowledge/ENVIRONMENT.md` before delegating or running project commands. Use its single verification probe; refresh it if stale.
- Observe FlyByWire phase checkpoints. Do not begin implementation before the active workflow permits it.
- Delegate only independent workstreams with disjoint files. Use the configured secondary profile for mechanically verifiable work; use the primary profile for judgment-heavy work when the host supports that choice.

## Architecture Constraints

- Keep catalog data, generation algorithms, coordinate math, and validation independent of KSP, Unity, Windows, and graphics APIs.
- Put file I/O, shader compilation, D3D11 integration, Win32, and Dear ImGui behind infrastructure boundaries.
- The standalone generator is a consumer of the library; generator-only behavior must not leak into the core API.
- Preserve source-star identity and documented coordinate conventions across conversion, save/load, rendering, and export.
- Avoid global mutable state. Renderer instances must own their resources and have explicit lifetimes.
- Do not copy HYG-derived data without its CC BY-SA 4.0 attribution and share-alike notices. Keep code and data licensing distinct.

## Commit Procedure

Follow [Conventional Commits 1.0.0](https://www.conventionalcommits.org/en/v1.0.0/) for every commit:

```text
<type>[optional scope]: <imperative summary>

[optional body]

[optional footer(s)]
```

- Common types: `feat`, `fix`, `docs`, `style`, `refactor`, `perf`, `test`, `build`, `ci`, `chore`, and `revert`.
- Use a concise imperative summary, normally no more than 72 characters.
- Use scopes such as `catalog`, `generator`, `renderer`, `shaders`, `converter`, `viewport`, or `repo`.
- Keep each commit to one coherent, verified change. Run the relevant build and test commands before committing.
- Mark breaking changes with `!` after the type/scope and explain them in a `BREAKING CHANGE:` footer.
- Do not commit build outputs, local IDE state, credentials, or temporary captures.
- Push verified commits to `origin/main` by default. Never rewrite published history without explicit approval.

## Build and Test

Run from the repository root in Git Bash on the current development machine:

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug
"$CTEST" --preset windows-msvc-debug
```

Release verification uses `windows-msvc-release` for the build and test presets. If CMake/CTest are on `PATH`, use `cmake` and `ctest` directly with the same preset names.

The bootstrap scenario is `./build/windows-msvc/Debug/TheStarsGenerator.exe --version`, which must print `TheStars Generator 0.1.0`.

## Verification Scope

Choose verification based on the behavior and files actually changed. Do not use full builds, complete test batteries, or repeated runs as generic process ceremony.

- **Documentation-only edits**: inspect the diff and run only relevant link/content checks. Do not compile or run full CTest suites.
- **Comment-only edits**: no tests unless they affect generated documentation or another checked artifact.
- **Package-documentation edits**: run package link/content checks when package files change. Rebuild packages only when an updated artifact is requested or required for the deliverable.
- **Individual test changes**: run the affected test directly before considering broader coverage.
- **Localized code changes**: compile and run focused tests first. Broaden verification only for affected shared contracts, public interfaces, cross-configuration behavior, or release requirements.
- **Full Debug/Release verification**: reserve for code/build changes that genuinely need both configurations, final release acceptance, or an explicit user request.
- **Repeated runs**: use only for performance measurement, concurrency/race investigation, intermittent failures, or other variance-sensitive behavior.
- **Nonfunctional follow-up edits**: do not repeat identical checks already valid for the unchanged behavior.

When delegating, include only the verification commands justified by the subagent's scope. Do not instruct agents to run full suites or repeated process loops by default. If broader verification later becomes necessary, explain the specific reason for expanding it.
