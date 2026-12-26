# Chunk Contract: Consumer and User Documentation

## Plan: TheStars Implementation
## Date: 2026-12-26
## Chunk ID: C40
## Advances Milestone: M12

### Scope

- Produce complete external-consumer, generator, catalog-tool, and profiling documentation matching the verified runtime through C39 and subsequent user-approved fixes.
- Improve public API comments where needed, complete the minimal example guide, and add final real generator documentation images.
- Audit documentation links, UI string inventory, and license/attribution references. Do not begin C41 package creation or claim final acceptance until C41.

### Inputs (must exist before starting)

- C37/C38 provide live profiling and full AMD benchmark reports; C39 native audit is complete.
- Current runtime includes Legacy 0.5-pixel default, 1–100° multiplicative zoom, responsive generation, persistent rotation/explicit unlock, and fixed folder dialogs.
- Existing README/tools/example docs, design specification, data notices, and public headers are available.

### Outputs (must be created/changed)

- `docs/INTEGRATION.md` — CMake targets, caller-owned D3D11 API, catalog/camera/settings flow, coordinates, state/thread/device-loss contracts, profiling, and minimal-consumer path.
- `docs/GENERATOR.md` — launch, catalog workflows, New/Generate/Cancel, render settings/defaults, save/unlock semantics, export, session/settings, dialogs, performance UI, troubleshooting.
- `docs/CATALOGS.md` — STRC v4–v6 compatibility, conversion/validation/build CLIs, expanded CSV/catalogs, procedural recipes, deterministic behavior, and data licensing.
- `docs/PERFORMANCE.md` — timing definitions/validity, deferred query behavior, full/smoke benchmark commands, report schema/content, reference environment and interpretation.
- `docs/VALIDATION.md` or focused equivalent — standard test/build/render/benchmark/native verification entry points.
- `docs/images/` final inspected generator PNG(s), including starfield and Performance views.
- Public API comment and root/example README updates needed for current behavior and discoverability.
- Documentation/link/string/license audit tests or checked tooling as appropriate; raw evidence in `IMPEDIMENTS.md`.

### Required Content and Accuracy

- Show a complete external `find_package`/`TheStars::Core`/`TheStars::D3D11` integration path and a minimal call sequence using caller-owned device, immediate context, and RTV. Explain target clearing, ResizeTarget, SetCatalog, Render, GetStatistics, profiling controls/reset, and destruction/recreation.
- Document right-handed directions, Euler X→Y→Z catalog rotation, top-left pixels, radians in Core Camera/degrees in viewport, fixed 90° cubemap faces, and output/bloom options.
- Explain Legacy fixed-pixel versus Angular optical sizing without presenting a Gaussian PSF as a star's physical disk. Fresh default is Legacy 0.5 px; existing sessions retain saved choices.
- Document explicit New → edit → Generate workflow, current-sky preservation, worker supersession/cancellation, pending drafts, and clean shutdown.
- Document Save/Save As rotation persistence, explicit unlocked save clearing ReadOnly, protected-copy behavior, failure preservation, and the fact that STRC reload mints a runtime catalog ID while preserving star-record IDs.
- Include all controls, isolated smoke usage, clean extracted-package behavior, and actionable common errors.
- Document both HYG CC BY-SA 4.0 and Tycho-2 CC BY-NC 3.0 IGO noncommercial terms distinctly; include source/notice links and no misleading license statement.
- Performance docs distinguish observed offscreen loop FPS from interactive/vsync FPS, CPU submit from observed frame interval, and presenter generation-drain latency from benchmark synchronous generation time. Reference measured hardware without universal performance claims.
- All commands and paths are checked against current CMake targets and runtime behavior. No future/planned features are described as available.
- Every Section 7 string ID is defined once and referenced or explicitly reserved with a reason/owner. Documentation images are actual current generator captures with no synthetic sky represented as real.

### Verification

- Run a documentation link/path/target audit and all string/license inventory checks.
- Build and run the documented MinimalD3D11 and external installed-package instructions from a clean directory.
- Exercise documented generator controls and full/smoke benchmark commands; verify current documentation images visually.
- Full Debug/Release CTest passes with zero errors. No runtime code change is expected except correcting a confirmed documentation/API-comment mismatch.
- Verify C39 audit and C38 retained reports remain intact; preserve real user APPDATA and all prior artifacts.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Rollback

- Remove or revert C40 docs/images/comments/tests only. Preserve all runtime/profiling/native-audit behavior and retained evidence.
