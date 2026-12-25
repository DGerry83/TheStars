# Investigation Log: Catalog Rotation and Unlock State Not Persisted
## Date: 2026-12-25
## Status: Root Cause Identified
## Type: Bug

### Symptom / Scope Profile

- **Primary Symptom / Goal**: After unlocking the bundled real-sky catalog, zeroing rotation, saving, switching catalogs, and switching back, the user sees the original rotation and read-only protection.
- **Error Messages**: None; the user receives the normal catalog-saved success path.
- **Reproduction Steps**: Load `RealSky.bin`; confirm Unlock for Editing; set rotation X/Y/Z to zero; Save; load another catalog; reload `RealSky.bin`.
- **Conditions Required**: Catalog whose metadata has `ReadOnly=true`; rotation edited through the presenter's rendering controls.
- **Alternative Manifestations**: Save As writes the same stale catalog metadata. Rotation can appear to survive an application restart through `session.json`, while switching catalogs reloads the stale catalog header, producing inconsistent behavior.
- **Frequency**: Deterministic for all catalog rotation saves; read-only restoration occurs for every metadata-read-only catalog.

### Hypotheses Tested (bugs only)

| Hypothesis | Test Method | Result | Evidence |
|---|---|---|---|
| H1: Unlock did not occur or Save was rejected before writing | Trace Unlock/Save and inspect existing presenter tests | Rejected | `UnlockActiveCatalog` sets `ProtectionUnlocked_=true`; `EffectiveReadOnly` then permits Save. `PresenterTests.cpp:621-626` explicitly verifies SaveActiveCatalog succeeds and calls the repository after unlock |
| H2: Rotation sliders directly edit the catalog that Save serializes | Trace `SetRotation`, `SaveActiveCatalog`, `CatalogSaver`, and `StrcWriter` | Rejected | `SetRotation` (`GeneratorPresenter.cpp:377-381`) changes only `Rotation_`. Save passes `*ActiveCatalog_` unchanged at `:199`/`:235`. `StrcWriter.cpp:117-119` serializes `catalog.Metadata().Rotation`, which was never updated |
| H3: Unlock clears the persisted read-only metadata flag | Trace unlock/protect and STRC read/write flags | Rejected | Unlock changes only transient `ProtectionUnlocked_`. `StrcWriter.cpp:89-92` continues writing `Metadata().ReadOnly=true`; `StrcReader.cpp:152` restores that flag on load. `LoadCatalog` also resets `ProtectionUnlocked_=false` |
| H4: Rotation edits participate in dirty-state tracking | Inspect `SetRotation` and all `IsDirty_` assignments | Rejected | `SetRotation` neither marks dirty nor compares against catalog metadata. Save reports success and clears dirty without incorporating the edit |
| H5: Session persistence compensates for the catalog omission | Inspect `SaveSession`/`RestoreSession` | Confirmed as inconsistent fallback | Session stores `Rotation_` (`GeneratorPresenter.cpp:907`) and restores it at `:875`; explicit catalog switching instead uses catalog metadata through Composition, explaining why application restore and catalog reload can differ |

### Root Cause (bugs only)

- **Technical Cause**: C33 split live rotation into `GeneratorPresenter::Rotation_` to avoid per-frame GPU catalog uploads, but Save was left serializing the original immutable `ActiveCatalog_`. No save-time snapshot merges the current rotation into `CatalogMetadata`. The presenter separately treats unlock as transient `ProtectionUnlocked_`, never as an edit to persisted `CatalogMetadata::ReadOnly`.
- **Location**: `src/Application/Generator/GeneratorPresenter.cpp:177-249`, `:314-327`, `:377-381`; serialization at `src/Infrastructure/Catalog/StrcWriter.cpp:89-92,117-119`.
- **First Appearance**: Presenter split introduced in `0b34998 feat(generator): add presenter and view state`; exposed by C34 interactive controls.
- **Blame Commit**: `0b34998` for the rotation/save disconnect. Read-only restoration was an explicit transient-unlock design choice, but the user report establishes that its intended persisted semantics need confirmation.

### Data Loss / Risk Assessment

- **Corruption Risk**: No malformed catalog or unintended record mutation found; star records and IDs are untouched.
- **Affected State**: Intended rotation edits are silently omitted despite a success notification. Forced catalog switching loses the visible edit unless session restore later reapplies it. Read-only semantics are inconsistent with the user's expectation after an unlocked save.
- **Change Risk Level**: Medium because save must atomically update file and active immutable snapshot while preserving star identity, renderer rotation compensation, dirty state, failure preservation, and protected-copy behavior.

### Fix / Feature Candidates

- **Candidate 1 (recommended): Save current rotation and persist explicit unlock.** Mark rotation edits dirty relative to catalog metadata. On Save/Save As, construct a same-ID/same-recipe/same-records catalog with current rotation; when the user explicitly unlocked the catalog, save it with `ReadOnly=false`. Publish the saved snapshot on success so current state and subsequent reloads match disk. Protected Save As without unlock retains read-only metadata. **Pros**: matches the user's editing expectation and confirmation text; fixes dirty tracking and live/disk consistency. **Cons**: deliberately changes an unlocked file's future protection; re-protecting persisted metadata would require separate UI semantics later.
- **Candidate 2: Save rotation but retain read-only protection.** Perform the same metadata rotation snapshot and dirty-state fix, but always preserve `Metadata.ReadOnly`. **Pros**: fixes the definite data-loss bug while retaining protection on every reload. **Cons**: requires explaining that Unlock is temporary and does not address the user's stated expectation that the flag remains cleared.
- **Candidate 3: Session-only rotation.** Document that rotation is a session preference and never serialize it. **Pros**: avoids catalog snapshot mutation. **Cons**: contradicts existing STRC rotation metadata, catalog Save/Save As expectations, export workflows, and the observed switch/restart inconsistency.

### Phase 0 Disposition

No production code changed. The rotation omission is a confirmed bug; persisted read-only behavior needs the user's choice between Candidates 1 and 2. Candidate 1 is recommended from the reported workflow. Awaiting approval for Phase 1.
