# Investigation Log: Open Folder Invisible-Modal Hang
## Date: 2026-12-25
## Status: Root Cause Identified
## Type: Bug

### Symptom / Scope Profile

- **Primary Symptom / Goal**: The user reported: "When I tried to 'open folder' the program seemed to hang entirely." Investigate the hang and clarify the intended New/Generate workflow.
- **Error Messages**: None on stdout or stderr during the reproduced hang.
- **Reproduction Steps**: Launch `build/windows-msvc/Release/TheStarsGenerator.exe` with isolated APPDATA; click the Starfield panel's `Open Folder`; observe the main window and native dialog windows.
- **Conditions Required**: C34+ generator using `Win32FileDialog::ChooseFolder` with `SHBrowseForFolderW` and `BIF_NEWDIALOGSTYLE`.
- **Alternative Manifestations**: The Export tab's Open Folder button calls the same `ChooseFolder` implementation and is affected by the same path.
- **Frequency**: Reproduced on the first baseline run; flag-removal A/B run behaved differently immediately.
- **New/Generate Clarification**: `NewProceduralSky` intentionally preserves the current valid sky and resets the editable recipe to a pending draft. `SetGenerationSettings` edits that draft. Only an explicit successful `Generate` publishes the generated catalog. This matches DESIGN_SPEC generation-on-demand and failure-preservation requirements; C36 real external-input sessions observed `Generating...`, `Generation cancelled.`, and `Generated 50000 stars ...` after using the UI.

### Hypotheses Tested (bugs only)

| Hypothesis | Test Method | Result | Evidence |
|---|---|---|---|
| H1: The Open Folder button does not emit its action | Launch Release with isolated APPDATA; use real foreground mouse input at the visible Open Folder button; enumerate windows owned by the child PID | Rejected | A native `#32770` window titled `Browse For Folder` was created after the click, proving the UI/action/native-call path executed |
| H2: Catalog enumeration or folder selection processing hangs after choosing a folder | Inspect the native dialog before any folder selection; check main-window responsiveness with `SendMessageTimeoutW(WM_NULL)` | Rejected | The native dialog existed but was invisible; the main window changed from responsive before click to unresponsive for 7.5 seconds; no folder was selected and `RefreshCatalogList` was not reached |
| H3: `BIF_NEWDIALOGSTYLE` triggers an invisible modal in the current generator runtime | Baseline A run with `BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE`, then temporary diagnostic B run with only `BIF_RETURNONLYFSDIRS`; use identical input and measurements; restore original afterward | Confirmed | Baseline: dialog `visible=false`, main unresponsive, forced child termination required. Flag removed: dialog `visible=true` within 0.5 seconds, main answered messages, WM_CLOSE cancelled the dialog, main exited 0 with empty stdout/stderr |
| H4: Changing the entire process from COM MTA to STA is a sufficient safe correction | Temporary one-line diagnostic switch from `COINIT_MULTITHREADED` to `COINIT_APARTMENTTHREADED`; build Release and run the same reproduction; restore MTA afterward | Rejected as fix evidence | The STA experiment exited early with code `3221226356` (`0xC0000374`) and no dialog, so it neither proved a safe correction nor isolated a general COM-apartment rule. The flag-only MTA experiment is the valid controlled comparison |

### Root Cause (bugs only)

- **Technical Cause**: `Win32FileDialog::ChooseFolder` synchronously calls legacy `SHBrowseForFolderW` with `BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE`. In this application/runtime, that flag combination creates an invisible modal Browse For Folder dialog. The synchronous native call waits for input that the user cannot provide, while the owned generator window is disabled and appears hung. Removing only `BIF_NEWDIALOGSTYLE` produces a visible, cancellable picker under the unchanged MTA runtime.
- **Location**: `src/Infrastructure/Generator/Win32FileDialog.cpp:229-258`, specifically `info.ulFlags` and the synchronous `SHBrowseForFolderW(&info)` call.
- **First Appearance**: C34 generator integration.
- **Blame Commit**: `fe3cb47 feat(generator): integrate interactive starfield preview`; `git log -S BIF_NEWDIALOGSTYLE` identifies this commit.

### Data Loss / Risk Assessment

- **Corruption Risk**: No persistent settings/catalog corruption was found. The failure occurs before folder selection or catalog mutation.
- **Affected State**: Forced termination of a hung interactive process can lose unsaved in-memory drafts or camera changes; automated reproduction used isolated APPDATA and terminated only its own child process.
- **Change Risk Level**: Low for removing one legacy UI flag; Medium for replacing the dialog implementation with COM `IFileDialog` because resource/lifetime/error paths expand.

### Fix / Feature Candidates

- **Candidate 1 (recommended)**: Remove `BIF_NEWDIALOGSTYLE`, retain `SHBrowseForFolderW` with `BIF_RETURNONLYFSDIRS`. **Pros**: one-line minimal fix; directly passed the controlled reproduction; preserves MTA and existing cancellation/resource flow. **Cons**: uses the older folder-browser presentation rather than the newer dialog style.
- **Candidate 2**: Replace `SHBrowseForFolderW` with COM `IFileDialog` using `FOS_PICKFOLDERS`. **Pros**: current Windows picker API and modern UI. **Cons**: larger Infrastructure change, additional COM option/result/resource paths, and requires fresh open/select/cancel verification; not necessary to resolve the confirmed trigger.

### Diagnostic Cleanup

- Restored `COINIT_MULTITHREADED` and restored `BIF_NEWDIALOGSTYLE` after the A/B experiments.
- Rebuilt the original Release `TheStarsGenerator` target successfully.
- `git diff -- src/Composition.cpp src/Infrastructure/Generator/Win32FileDialog.cpp` was empty after restoration.
- No production fix has been applied during Phase 0.
