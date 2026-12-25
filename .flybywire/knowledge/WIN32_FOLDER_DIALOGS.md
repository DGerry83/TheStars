# Win32 Folder Dialog Runtime Note

## Symptom

The generator became unresponsive after Open Folder because an owned `Browse For Folder` modal existed but was invisible.

## Confirmed Trigger

In this application's MTA/D3D11/ImGui runtime, legacy `SHBrowseForFolderW` with `BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE` produced the invisible modal. Removing only `BIF_NEWDIALOGSTYLE` produced a visible, cancellable picker under unchanged MTA.

## Resolution and Verification

Use `BIF_RETURNONLYFSDIRS` without the new-style flag in `Win32FileDialog::ChooseFolder`. Do not infer that changing the whole process to STA is safe; that separate experiment failed and was reverted.

`tests/FolderDialogSmoke.py` exercises both Starfield and Export entry points with real input, verifies visible owned native dialogs and quiet cancellation, uses isolated APPDATA, and terminates only its own child on failure. Full investigation: `.flybywire/finished/2026-12-25_Bug_FolderDialogHang/`.
