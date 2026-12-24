# Agent Instructions — TheStars

## Project Overview

- **Purpose**: A reusable C++ and HLSL library for rendering real-sky and procedurally generated star catalogs, accompanied by conversion tools and a standalone DirectX/Dear ImGui generator.
- **Source implementation**: `C:\Users\Matt\source\repos\CinematicShaders`; treat it as read-only unless the user explicitly requests changes there.
- **Project root**: `C:\Users\Matt\source\repos\TheStars`
- **Primary remote**: `https://github.com/DGerry83/TheStars`
- **Default branch**: `main`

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
- Push only when the user asks. Never rewrite published history without explicit approval.

## Build and Test

Build and test commands will be added during project bootstrap. The environment cache records locally available toolchains.
