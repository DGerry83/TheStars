# Planning Worksheet: Open Folder Invisible-Modal Hang
## Date: 2026-12-25
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| Native folder request | One `ChooseFolder` invocation | UTF-8 title, owner HWND | Calls `Win32FileDialog`; returns path or Error | Transient |
| Native folder result | Selected filesystem path | `Result<std::filesystem::path>`; `Cancelled` on dismissal | Consumed by `GeneratorPresenter` or export settings | Transient |
| Generator view action | `kViewActionOpenBrowseFolder` or `kViewActionChooseExportFolder` | Passive bit flag | Emitted by `ImGuiGeneratorView`; handled by `Composition` | Transient |

No persistent state shape changes.

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|---|---|---|
| `ImGuiGeneratorView` | Emits the user's folder-dialog intention | Command |
| `Win32FileDialog` | Displays a visible native filesystem picker and returns its checked result | Both |
| `Composition` | Routes a selected catalog folder to the presenter or an export folder to settings | Command |
| `GeneratorPresenter` | Refreshes catalog entries for a selected folder | Command |
| Folder-dialog smoke | Exercises native picker visibility, cancellation, and clean generator lifetime through external input | Query |

### Step 3 — Data Flow

```text
[Mouse input] --(view action bit)--> [ImGuiGeneratorView]
    --(action)--> [Composition]
    --(UTF-8 title + owner HWND)--> [Win32FileDialog::ChooseFolder]
    --(BROWSEINFOW with safe flags)--> [SHBrowseForFolderW]
    --(Result<path> or Cancelled)--> [Composition]
    --(selected path)--> [Catalog list refresh | ExportDefaults update]

[External smoke input] --> [Visible native #32770 dialog]
    --(WM_CLOSE)--> [Cancelled result] --> [Responsive generator] --(WM_CLOSE)--> [Clean exit]
```

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `IFileDialog::ChooseFolder(title)` | Application | `Win32FileDialog` | `GeneratorPresenter`, `Composition` | Platform-neutral folder selection with typed cancellation |
| `IFileSystem::Exists` | Application | `WindowsFileSystem` | Repositories/Composition | Existing checked filesystem behavior, unchanged |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure.
- [x] Application imports from Core only.
- [x] Infrastructure imports from Core and Application.
