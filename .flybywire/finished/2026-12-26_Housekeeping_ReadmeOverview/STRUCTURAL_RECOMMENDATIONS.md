# Structural Recommendations: README Overview Cleanup
## Date: 2026-12-26

No source-code structural refactoring is recommended or authorized in this housekeeping session.

### Documentation Structure

- Root `README.md`: concise project landing page and navigation.
- `docs/BUILDING.md`: detailed build/dependency/offline instructions.
- `docs/INTEGRATION.md`: external consumer API and renderer contracts.
- `docs/GENERATOR.md`: interactive application workflows.
- `docs/CATALOGS.md` and `tools/README.md`: catalog formats and tool reference.
- `docs/PERFORMANCE.md`: profiling and benchmark reference.
- `docs/VALIDATION.md`: verification and string/evidence inventory.
- `cmake/PackageREADME.md`: package-specific landing page with only package-valid links.

Any future consolidation of runtime modules or public APIs requires a separate feature/refactoring workflow and is outside this contract.
