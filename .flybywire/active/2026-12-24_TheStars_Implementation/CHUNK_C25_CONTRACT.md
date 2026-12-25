# Chunk Contract: Renderer Safety and PSF Verification

## Plan: TheStars Implementation
## Date: 2026-12-24
## Chunk ID: C25
## Advances Milestone: M7

### Scope

- Add focused D3D11 state, early-failure, resource-lifetime, allocation, and device-error tests for the completed Classic/Soft renderer.
- Verify angular/legacy PSF and additive-overlap contracts remain correct after both presentation paths.
- Exercise device-removal error mapping and caller-directed recreation through a controlled test seam or fake without causing a real system GPU reset.
- Make only minimal production fixes required by newly discovered defects. Do not add cubemaps, UI, export, or new render features.

### Inputs (must exist before starting)

- C24 is committed in `db124d5`; both presentation paths pass 323 focused checks.
- C19 resource-factory tests and C21-C24 state/PSF/expanded tests exist.
- `reference/08-native-interop.md` applies.

### Outputs (must be created/changed)

- `tests/Infrastructure.Tests/D3D11StateTests.cpp`
- Minimal production test seams or fixes only where required for verifiable failure paths, confined to D3D11 renderer/resource/scope modules.
- Any defect/ruling recorded in `IMPEDIMENTS.md` without editing frozen gates.

### Constraints

- Test all touched D3D11 state after success and early failures, including PS CB/sampler, VS CB/resources, SRV hazard restoration, RTV/DSV, IA, viewport, blend/depth/raster state.
- Exercise renderer Create/SetCatalog/ResizeTarget/Render failures with stable errors and no partial-state publication. Use real invalid D3D11 requests where possible; a controlled fake/test seam is permitted for device-removal mapping without destabilizing the machine.
- Verify caller-directed renderer recreation succeeds after a simulated removal, with no stale catalog/device/resource state carried into the new instance.
- Verify zero steady-state allocation, stable COM refcounts, Map/Unmap symmetry, and complete teardown under repeated failure loops.
- Verify angular tangent sizing, legacy pixels, flux conservation, overlap energy, both bloom modes, and real/expanded catalog regression tests remain green.
- No production global mutable state, process-global OS mutation, or broad refactor.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Native / Hot-Path Checklist

- **Process-global state**: none changed.
- **Hot-path allocation**: zero steady-state allocations; test-only instrumentation must not become production behavior.
- **Resource symmetry**: every acquired native resource has a verified release on all success/failure paths.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Run focused D3D11StateTests repeatedly in both configurations with no failures/leaks.
- Report the exact device-removal test seam and distinguish simulated error-path verification from a real hardware reset, which must not be triggered.
- Run version scenarios, Release install/external consumer, and dependency audits.
- Clean temporary outputs/caches and preserve C22 validation images.
- Completion closes M7 and unblocks cubemap export in C26.

### Rollback

- Revert C25 tests and any C25 production changes; restore the last verified C24 behavior.
