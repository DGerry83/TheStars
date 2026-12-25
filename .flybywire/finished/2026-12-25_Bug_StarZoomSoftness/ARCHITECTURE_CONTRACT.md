# Architecture Contract: Sharp Point-Source Default and 1° Preview Zoom
## Date: 2026-12-25
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Change Specifics

- **Root Cause**: Angular default sizing broadens point-source stars during zoom; interactive FOV is limited to 20°.
- **Trigger Conditions**: Fresh generator defaults and mouse-wheel preview zoom.
- **First Appearance**: C20 shader/default path and C05/C30 viewport limits.
- **Data Loss Risk**: None; no catalog or settings mutation outside normal clean-exit persistence.
- **User-Approved Scope**: Default to Legacy 0.5 px, permit FOV down to 1°, and retain a rebuilt runtime for user review before later chunks.

### Structural Invariants

- `RenderSettings{}` uses `StarSizeMode::Legacy` and `LegacyPixelSigma == 0.5F`.
- Viewport camera canonical bounds are 1–100°; public Core `Camera` continues accepting any finite FOV in `(0, pi)`.
- Wheel zoom is multiplicative by `0.95` per inward notch and division by `0.95` outward, clamped to 1–100°. Initial 60° inward result is 57°.
- Angular mode and its existing CPU/GPU formula remain available; no HLSL or shader-layout change is needed.
- Existing valid sessions retain saved render preferences and FOV; schema version remains 1. Previously valid 20–100° sessions require no migration.
- Public API signatures, catalog data, worker generation, folder dialogs, export behavior, and renderer state contracts remain unchanged.
- No new dependencies; tests use isolated APPDATA and preserve existing real user files.

### Files to Modify

| File | Change Type | Invariants Applied | Risk Level | Lines Affected (Est.) |
|---|---|---|---|---|
| `include/TheStars/Core/RenderSettings.h` | Modify | Default Legacy; retain 0.5 px and all other defaults | Low | 1 |
| `src/Core/Catalog/SettingDescriptor.cpp` | Modify | Canonical viewport FOV 1–100° | Low | 1 |
| `src/Infrastructure/Generator/Win32InputRouter.h/.cpp` | Modify | Multiplicative bounded wheel zoom | Medium | 5-10 |
| `assets/config/session.schema.json` | Modify | Schema v1 FOV minimum 1 | Low | 1 |
| `src/Composition.cpp` | Modify smoke only | Updated deterministic wheel expectation | Low | 1-3 |
| Core/Infrastructure/Application tests | Modify | Defaults, bounds, zoom, persistence, renderer parity | Medium | Focused assertions only |
| `README.md` | Modify | Document Legacy default and 1–100° multiplicative zoom | Low | 2-5 |
| Bug-session artifacts | Add/update | Raw evidence, audit, and closure | Low | As needed |

### Fix Strategy

- **Approach**: Use the existing Legacy analytic Gaussian path and extend only the generator-facing camera bounds/control law.
- **Rollback Strategy**: Restore the four default/bounds/input edits and associated schema/test/docs changes; no binary data or schema-version rollback.
- **Similar Code Search**: Audit all FOV bounds, 20°/58° test assumptions, default StarSizeMode expectations, schema constraints, comments, and README control text. Do not alter fixed 90° cubemap FOV.

### Migration Strategy

No version or format migration. Existing sessions restore unchanged; fresh sessions use the new default. The user can select Legacy explicitly if an existing session has Angular saved.

### Sub-Agent Scopes

One implementation agent owns the scoped production/test/docs changes and verification. Parent owns final audit, runtime handoff, commit, and push. No parallel scopes.
