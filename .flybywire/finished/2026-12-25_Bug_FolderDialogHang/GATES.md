# Frozen Acceptance Gates: Open Folder Invisible-Modal Hang
## Frozen At: 2026-12-25T12:51:32-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

GATES.md is frozen. Criteria and timestamp must not change after user approval. Verdict evidence is recorded in PROGRESS_LOG.md and AUDIT_REPORT.md.

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---|---|---|---|---|
| G1 | The same external-input reproduction that produced an invisible Starfield Browse For Folder and unresponsive main window now produces a visible dialog, supports quiet cancellation, and exits 0 with isolated APPDATA | Implementer / parent | PENDING | Baseline in INVESTIGATION_LOG.md; after evidence required in PROGRESS_LOG.md |
| G2 | The Export Open Folder path also produces a visible native dialog, supports quiet cancellation, and returns to a responsive generator without selecting or writing a folder | Implementer / parent | PENDING | External folder-dialog smoke result |
| G3 | Debug and Release generator/library builds complete with zero errors; full CTest including the new regression test passes | Implementer / parent | PENDING | Build and CTest raw counts |
| G4 | Existing Ctrl+O file-dialog cancellation, generation/session behavior, public interfaces, dependency boundaries, and retained artifacts remain valid; tests never write real user APPDATA | Parent auditor | PENDING | Adjacent tests, diff/dependency/artifact audit |

## Session Verdict

- **Verdict**: PENDING
- **Reason**: Implementation has not begun; all gates require verification.
