# Architecture Contract: Catalog Rotation and Unlock Persistence
## Date: 2026-12-25
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Change Specifics

- **Root Cause**: Save serializes stale immutable metadata while rotation lives only in presenter state; unlock changes only transient protection.
- **Trigger Conditions**: Rotation Save/Save As and unlocked catalog save followed by catalog reload.
- **First Appearance**: C33 commit `0b34998`, exposed by C34.
- **Data Loss Risk**: Existing intended edits are omitted despite success; no malformed data found.
- **User-Approved Behavior**: Save current rotation; explicitly unlocked saves produce editable catalogs; publish saved values as active.

### Structural Invariants

- Saved catalogs retain their existing ID, recipe version, star records, display name, origin, provenance, and all unrelated metadata.
- Save/Save As merge current `Rotation_` into a replacement immutable catalog before repository writing.
- Persisted `ReadOnly` becomes false only when the catalog was explicitly unlocked before that save. Protected Save As copies retain read-only metadata.
- Repository failure does not change active catalog, publisher snapshot, path, protection, or dirty state. Publication occurs only after repository success.
- Publication failure after a file write returns an actionable error and does not falsely report a fully successful state update.
- Rotation edits mark a separate rotation-dirty flag relative to active metadata; reverting rotation clears only that flag and never clears an existing unsaved-generated-catalog dirty flag.
- Successful save publishes the same snapshot into presenter/publisher, clears both dirty flags, resets temporary unlock state, and updates a matching cached catalog-list entry.
- Live/export rotation uses the same current values before and after save; no per-frame catalog upload is introduced.
- No public function signature, schema, binary format, renderer/HLSL, worker, or folder-dialog changes.

### Files to Modify

| File | Change Type | Invariants Applied | Risk Level | Lines Affected (Est.) |
|---|---|---|---|---|
| `src/Application/Generator/GeneratorPresenter.h` | Modify | Private save-snapshot helper and independent rotation-dirty state | Medium | 5-10 |
| `src/Application/Generator/GeneratorPresenter.cpp` | Modify | Dirty tracking, save merge, post-save publication/list cache, failure preservation | High | 60-120 |
| `src/Application/Generator/GeneratorStateView.cpp` | Modify | Project combined catalog/rotation dirty state | Low | 1 |
| `tests/Application.Tests/PresenterTests.cpp` | Modify | Save/reload/protection/revert/failure regression coverage | Medium | Focused test block |
| `README.md` | Modify | Document saved rotation and explicit unlock persistence | Low | 1-3 |
| Bug-session artifacts | Add/update | Raw evidence and audit | Low | As needed |

### Fix Strategy

- **Approach**: Construct and save an explicit immutable metadata-updated catalog, then publish it only after repository success.
- **Rollback Strategy**: Revert the presenter/projection/test/docs changes; no data-format or API migration is needed.
- **Similar Code Search**: Audit SaveActiveCatalog, SaveCatalogAs, dialog variants, New/Load/Restore/Generate dirty resets, Composition upload/rotation compensation, catalog list metadata, and STRC read/write fields.

### Migration Strategy

None. Existing STRC v6 and session schema remain unchanged. Existing files change only when the user explicitly saves them.

### Sub-Agent Scopes

One implementation agent owns presenter/tests/docs and real-file verification. Parent owns audit, final runtime verification, commit, and push. No parallel scopes.
