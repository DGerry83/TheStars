# Frozen Acceptance Gates: Catalog Rotation and Unlock Persistence
## Frozen At: 2026-12-25T13:56:06-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

GATES.md is frozen. Criteria and timestamp must not change after user approval. Verdict evidence is recorded separately in PROGRESS_LOG.md and AUDIT_REPORT.md.

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---|---|---|---|---|
| G1 | An unlocked real-sky-style catalog edited to zero rotation and saved writes zero rotation and ReadOnly=false, publishes those values, and retains them after switching away and reloading with identical star records/ID | Implementer / parent | PENDING | Presenter regression and real temporary RealSky copy verification |
| G2 | Protected in-place Save remains rejected; protected Save As writes current rotation while retaining ReadOnly; unlocked Save As clears it; rotation revert and generated-catalog dirty behavior remain correct | Implementer / parent | PENDING | Focused presenter matrix tests |
| G3 | Repository failures preserve previous active/publisher/path/protection/dirty state; successful save does not alter rendered orientation or introduce per-frame catalog uploads | Implementer / parent | PENDING | Failure-injection and Composition/render evidence |
| G4 | Debug and Release builds complete with zero errors and full CTest passes, including folder dialog, generation, export, and session regressions | Implementer / parent | PENDING | Build and CTest raw counts |
| G5 | Public interfaces, formats, dependencies, bundled assets, retained artifacts, and real user settings remain preserved; tests use isolated copies/APPDATA | Parent auditor | PENDING | Diff, package, hashes, and process/filesystem audit |

## Session Verdict

- **Verdict**: PENDING
- **Reason**: Implementation has not begun; all gates require verification.
