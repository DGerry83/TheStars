# Audit Report: Open Folder Invisible-Modal Hang
## Date: 2026-12-25
## Type: Bugfix

### Gate Verdicts

| Gate ID | Criterion | Verdict | Evidence |
|---|---|---|---|
| G1 | Original Starfield invisible-modal reproduction now visible/cancellable with clean exit | PASS | Pre-fix regression failed with zero visible dialogs; post-fix parent Release rerun showed one visible owned dialog in 132.53 ms, WM_CLOSE in 40.24 ms, responsive main, exit 0; implementer Debug/Release and 5x repeats passed |
| G2 | Export folder path visible/cancellable without selection or folder writes | PASS | Parent Release rerun visually verified Export tab swap, showed Output Folder prompt in 66.77 ms, cancelled in 40.51 ms; isolated export setting unchanged and default export folder existence unchanged |
| G3 | Debug/Release builds and full tests pass | PASS | Implementer standard `build/windows-msvc` full CTest 34/34 Debug (114.22s) and 34/34 Release (48.65s); zero build errors/warnings; folder regression 5/5 repeats in both configurations |
| G4 | Adjacent behavior, interfaces, dependencies, artifacts, and real user state preserved | PASS | Full suites passed; one production line changed; no public header/Composition/root CMake changes; 13 retained artifact hashes unchanged; real APPDATA settings/session hashes, sizes, mtimes unchanged; parent direct test used isolated APPDATA |

### Session Verdict

- **Verdict**: CONTINUE
- **Reason**: All frozen gates PASS; original reproduction is fixed in both configurations and no blocking violations were found.

### Frozen Gates Integrity

- [x] GATES.md exists and was frozen before implementation at `2026-12-25T12:51:32-05:00`.
- [x] GATES.md was not modified after freezing; size and mtime remained unchanged.
- [x] Criteria, timestamp, and verdict cells were not edited; evidence and verdicts are recorded separately in PROGRESS_LOG.md and this audit.

### Invariant Check Results

- [x] Public interfaces preserved: `include/`, `IFileDialog.h`, and `Win32FileDialog.h` have no diff.
- [x] Shared state shape stable: no model, presenter, settings, session, or recipe changes.
- [x] Language/runtime compliance: existing C++20 and Python 3.11+ stdlib only; MTA retained.
- [x] Public utility function signatures stable: `ChooseFolder(const std::string&) const` unchanged.
- [x] Minimal change principle followed: one production line, one focused test, nine test-registration lines.
- [x] Layered dependency direction preserved: only Infrastructure implementation and tests changed.

### Principles & Anti-Patterns Check

- [x] Single Responsibility Principle: `Win32FileDialog` remains the native dialog adapter; the Python test owns external regression automation.
- [x] Separation of Concerns: no platform code entered Core/Application.
- [x] Dependency Inversion: Composition still consumes Application `IFileDialog`.
- [x] No global mutable production state introduced.
- [x] No God Class, Spaghetti Code, Golden Hammer, or Leaky Abstraction introduced.
- [x] Existing Win32 constants remain native API values; no unrelated magic values added to production.

### Bugfix Verification

- [x] Root cause actually fixed: the confirmed `BIF_NEWDIALOGSTYLE` trigger was removed.
- [x] Reproduction steps no longer trigger the bug: parent and implementer post-fix runs show visible dialogs and clean cancellation.
- [x] No collateral damage: 34/34 Debug and Release tests passed.
- [x] Similar bugs checked: all folder entry points and native dialog APIs searched.
- [x] Before/After evidence documented in INVESTIGATION_LOG.md and PROGRESS_LOG.md.

### Similar Bugs Sweep

- **Pattern Searched**: `SHBrowseForFolderW`, `BROWSEINFOW`, `BIF_NEWDIALOGSTYLE`, `ChooseFolder`, `GetOpenFileNameW`, `GetSaveFileNameW`.
- **Files Checked**: All C++ source/header files; focused review of `Win32FileDialog.cpp`, both Composition folder handlers, and both view buttons.
- **Findings**: Exactly one production `SHBrowseForFolderW` call and no remaining `BIF_NEWDIALOGSTYLE`; both folder buttons use the fixed method. File open/save use separate common-dialog APIs and their tests pass.

### Violations Found

None.

### Recommendations

Clear to proceed. Deliver the rebuilt Release runtime and retain the regression test in CTest.

### Parent Direct Verification

```text
TheStars Generator 0.1.0
FolderDialogSmoke passed: Starfield visible=132.53ms/cancel=40.24ms; Export visible=66.77ms/cancel=40.51ms; exit=0; stdout/stderr empty; isolated APPDATA removed.
```
