# Audit Report: Catalog Rotation and Unlock Persistence
## Date: 2026-12-25
## Type: Bugfix

### Gate Verdicts

| Gate ID | Criterion | Verdict | Evidence |
|---|---|---|---|
| G1 | Unlocked zero-rotation save persists editable metadata and reloads with identical records | PASS | Pre-fix regression failed 17/190; final 194/194 Debug/Release. Real UI temp-copy workflow in both configs wrote rotation 0/0/0, ReadOnly=false, 109400 identical records, and retained values after list switch + Ctrl+O reload. Runtime CatalogId remains identical in-session; STRC reload mints a new runtime ID as documented |
| G2 | Protected/unlocked Save As, dirty revert, and generated dirty behavior | PASS | Presenter matrix covers protected in-place rejection, protected copy rotation+ReadOnly=true, unlocked copy ReadOnly=false, clean rotation revert, unsaved-generated dirty preservation, list-cache update, and protection reset |
| G3 | Failure preservation and orientation/upload consistency | PASS | Repository and injected publication failures preserve active/publisher/path/protection/dirty state with actionable diagnostics. Real UI before/after-save orientation centroid shift 0.122 px (<0.5), subsequent steady sample byte difference 0; Composition unchanged and still uploads only changed snapshots |
| G4 | Debug/Release builds and full tests | PASS | Zero errors/warnings; full standard-tree CTest 34/34 Debug (113.46s) and 34/34 Release (48.32s), including ShellSmoke and FolderDialogSmoke. Parent direct Release PresenterTests 194/194 |
| G5 | Interfaces, formats, dependencies, assets, and user state preserved | PASS | Public signatures/include tree/STRC schema/renderer/worker/dialog code unchanged; package links unchanged; 16 bundled/retained hashes unchanged; real APPDATA hashes/sizes/mtimes unchanged; isolated test cleanup passed |

### Session Verdict

- **Verdict**: CONTINUE
- **Reason**: All gates PASS; the original user workflow succeeds on the rebuilt Debug and Release runtimes.

### Frozen Gates Integrity

- [x] GATES.md exists and was frozen before implementation at `2026-12-25T13:56:06-05:00`.
- [x] GATES.md was not modified after freezing; size/mtime remained unchanged.
- [x] Verdict evidence is recorded separately in PROGRESS_LOG.md and this audit.

### Invariant Check Results

- [x] Public interfaces preserved: only private presenter helpers/state added.
- [x] Shared state shape stable: public `GeneratorViewState` and serialized schemas unchanged.
- [x] Language/runtime compliance: existing C++20, Core-only Application dependencies.
- [x] Public utility signatures stable: no renderer/catalog/repository signature changes.
- [x] Minimal change principle followed: five focused production/test/doc files.
- [x] Layering and native owner-thread publication preserved.

### Principles & Anti-Patterns Check

- [x] Presenter coordinates edit intentions; repository persists; publisher owns immutable publication.
- [x] No global mutable state, God Class expansion, or dependency inversion violation.
- [x] Save snapshot retains all record/provenance values rather than duplicating binary-format logic.
- [x] Rotation dirty state is independent of unsaved generated-catalog state.

### Bugfix Verification

- [x] Root cause fixed: current rotation is merged into the save snapshot.
- [x] Explicit unlocked save persists ReadOnly=false; protected copies retain protection.
- [x] Original UI reproduction succeeds on the new build.
- [x] Repository/publication failures preserve previous state.
- [x] Similar save/dialog/generation/session paths checked and full suites pass.
- [x] Before/after evidence documented in PROGRESS_LOG.md.

### Similar Bugs Sweep

- **Pattern Searched**: direct `ActiveCatalog_` saves, `RotationDirty_` resets, `IsDirty_` assignments, metadata publication, list caching, and rotation compensation.
- **Files Checked**: Presenter save/dialog/new/load/delete/generate/session paths, state projection, Composition, STRC reader/writer, and presenter tests.
- **Findings**: Both Save and Save As share the corrected helper. New/load/delete/restore/generation reset rotation dirty state appropriately. STRC runtime-ID behavior documented; star-record IDs remain exact.

### Violations Found

None.

### Recommendations

Clear to proceed. Deliver the new Release runtime for user review before C37-C41.
