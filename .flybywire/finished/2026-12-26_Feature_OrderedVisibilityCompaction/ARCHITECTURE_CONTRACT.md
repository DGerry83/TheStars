# Architecture Contract: Ordered GPU Visibility Compaction

## Date: 2026-12-26
## Type: Feature
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Feature Scope

Replace invisible-star vertex work with deterministic GPU visibility compaction using 256-thread local scans, a block-total scan, and catalog-order scatter. Preserve the 48-byte record layout, public APIs, catalog formats, culling math, projection, flux, additive blending, and output transforms.

### Structural Invariants

- Visible indices are unique and ascending by original catalog index; no atomic append determines order.
- The existing vertex-shader calculations are unchanged apart from catalog-index indirection.
- Empty catalogs render without dispatch/draw; non-empty resources are fully created before publication.
- All per-frame GPU resources are preallocated; no steady-state heap allocation or CPU readback is introduced.
- Caller compute shader, CB0, SRV0, and UAV bindings used by the implementation are captured/restored on every exit.
- Star Splat GPU timing includes compaction, indirect setup, and drawing.

### Native Interop & Hot-Path Checklist

1. **Process-global state**: None. Only the immediate D3D11 context is changed, under an expanded scoped capture/restore.
2. **Hot-path allocation**: Zero. Buffers/views/shaders are created during Create/SetCatalog; Render uses stack arrays and existing constant-buffer uploads.
3. **Resource symmetry**: ComPtr owns every new interface. SetCatalog uses local temporary resources and commits only after complete success; Impl destruction releases committed resources; state scope releases captured references after restoration.

### Files to Modify

| File | Change Type | Risk | Purpose |
|---|---|---|---|
| shaders/StarSplatCompact.compute.hlsl | Add | High | Visibility, block scan, ordered scatter |
| shaders/StarSplat.vert.hlsl / ShaderLayout.hlsli | Modify | High | Ordered index lookup and bindings |
| cmake/shaders.cmake | Modify | Medium | Compile/embed three CS entry points |
| D3D11ResourceFactory.h/.cpp | Modify | Medium | Checked compute-shader creation |
| D3D11RenderStateScope.h/.cpp | Modify | High | Caller compute-state restoration |
| D3D11Renderer.cpp | Modify | High | Resource ownership and pipeline dispatch |
| Focused D3D11 tests | Modify | High | Layout, determinism, state, faults, allocation |
| CHANGELOG.md / rendering docs | Modify | Low | Verified behavior and measurements |

### Migration Strategy

No public API, catalog, recipe, session, or package migration. Revert the isolated renderer/shader/test changes if correctness fails.

### Sub-Agent Scopes

Single implementation workstream because shaders, renderer resources, state restoration, and tests share contracts and must be reviewed together.
