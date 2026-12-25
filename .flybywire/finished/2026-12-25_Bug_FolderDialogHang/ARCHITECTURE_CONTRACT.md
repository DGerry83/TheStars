# Architecture Contract: Open Folder Invisible-Modal Hang
## Date: 2026-12-25
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Change Specifics

- **Root Cause**: `BIF_NEWDIALOGSTYLE` on the synchronous legacy `SHBrowseForFolderW` call creates an invisible modal dialog in the generator's current MTA runtime.
- **Trigger Conditions**: Clicking Open Folder in either Starfield or Export.
- **First Appearance**: C34, commit `fe3cb47`.
- **Data Loss Risk**: No persistent corruption; forced termination can lose unsaved in-memory changes.
- **Blame Analysis**: The new Win32 dialog adapter introduced the problematic style flag; earlier Ctrl+O validation did not exercise `ChooseFolder`.

### Structural Invariants

- `IFileDialog` and all public interfaces remain unchanged.
- The process remains COM MTA; no COM-apartment migration.
- Native dialogs remain owned by the generator, return `Cancelled` quietly, and do not change process CWD or environment.
- Dialog PIDL cleanup remains exactly once on every non-null result.
- Catalog publication, rendering, and generation worker behavior are untouched.
- Tests use isolated APPDATA and terminate only child processes they launch.
- No new library dependencies.

### Files to Modify

| File | Change Type | Invariants Applied | Risk Level | Lines Affected (Est.) |
|---|---|---|---|---|
| `src/Infrastructure/Generator/Win32FileDialog.cpp` | Modify | Remove only `BIF_NEWDIALOGSTYLE`; retain `BIF_RETURNONLYFSDIRS` and all result/resource logic | Low | 1 production line |
| `tests/FolderDialogSmoke.py` | Add | Real external input, visible-dialog and responsive-cancel checks for both call sites, isolated APPDATA | Medium | 100-180 |
| `tests/CMakeLists.txt` | Modify | Register bounded native folder-dialog smoke for Debug/Release generator | Low | 5-15 |
| Bug-session artifacts | Add/update | Preserve raw before/after evidence and gate verdicts | Low | As needed |

### Fix Strategy

- **Approach**: Remove the confirmed incompatible style flag; do not migrate the dialog API in this bugfix.
- **Lines Affected**: One production line plus a focused external regression test.
- **Rollback Strategy**: Restore the single flag and remove the regression test/registration if verification fails; no data migration or published API rollback.
- **Similar Code Search**: Search all source for `SHBrowseForFolderW`, `BIF_NEWDIALOGSTYLE`, `ChooseFolder`, and native dialog flags. Both user-facing folder actions share the one implementation; file open/save use `GetOpenFileNameW`/`GetSaveFileNameW` and remain separately tested.

### Migration Strategy

None. Internal implementation only.

### Sub-Agent Scopes

One implementation agent owns the dialog line, regression test, test registration, and raw before/after verification. Parent owns frozen-gate integrity, final audit, commit, and push. No parallel scopes.
