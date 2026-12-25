# Frozen Acceptance Gates: Sharp Point-Source Default and 1° Preview Zoom
## Frozen At: 2026-12-25T13:28:40-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

GATES.md is frozen. Criteria and timestamp must not change after user approval. Verdict evidence is recorded separately in PROGRESS_LOG.md and AUDIT_REPORT.md.

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---|---|---|---|---|
| G1 | A fresh session defaults to Legacy analytic Gaussian sizing at 0.5 px while preserving all other rendering defaults, and the UI/session projection reflects those values | Implementer / parent | PENDING | Core/presenter/view/session tests |
| G2 | Real wheel input supports multiplicative zoom throughout 1–100°, clamps at both bounds, restores 1° through session round-trip, and leaves fixed 90° cubemap FOV unchanged | Implementer / parent | PENDING | Input/session tests and interactive evidence |
| G3 | Legacy CPU/GPU projection remains sigma=0.5 px across 60°, 20°, and 1° FOV with deterministic valid rendering; Angular mode remains available and unchanged | Implementer / parent | PENDING | WARP projection/render tests |
| G4 | Debug and Release builds complete with zero errors and full CTest passes, including prior generation, export, and folder-dialog regressions | Implementer / parent | PENDING | Build and CTest raw counts |
| G5 | Public interfaces, existing user sessions/settings, retained artifacts, dependency boundaries, and all unrelated behavior remain preserved | Parent auditor | PENDING | Diff, package, preservation, and isolated-APPDATA audit |

## Session Verdict

- **Verdict**: PENDING
- **Reason**: Implementation has not begun; all gates require verification.
