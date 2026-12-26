# Housekeeping Contract: Root README Overview Cleanup
## Date: 2026-12-26
## Type: Housekeeping / Presentational Documentation
## Related Discovery: [DISCOVERY_LOG.md](DISCOVERY_LOG.md)

### Approved Targets

| Target | Action | Reason |
|---|---|---|
| Root `README.md` | Reduce to a concise overview, requirements, quick start, launch commands, documentation index, repository summary, and licensing summary | User-requested overview instead of general manual |
| `docs/BUILDING.md` | Add detailed requirements, CMake presets, machine-specific paths, offline dependencies, and build/test/troubleshooting instructions | Dedicated location for detailed build content |
| Existing `docs/GENERATOR.md`, `PERFORMANCE.md`, `CATALOGS.md`, `INTEGRATION.md`, `VALIDATION.md` | Add or cross-link only any unique root README detail not already covered | Prevent content loss and duplicate maintenance |
| `cmake/PackageREADME.md` | Add the new building guide to package navigation if added | Preserve extracted-package discoverability |
| `tests/Python.Tests/test_doc_audit.py` | Include the new guide in existing link/target/license audits | Mechanical verification |

### Deferred / Rejected Targets

- No runtime C++, HLSL, schema, catalog, settings, public API, test behavior, or asset edits.
- No changes to package layout or install rules beyond the existing `docs/` installation already covering the new guide.
- No deletion of workflow history or retained evidence.
- No reorganization of source files or other structural refactoring.

### Execution Ordering

1. Inventory unique content and destination coverage.
2. Add/synchronize `docs/BUILDING.md` and detailed-guide references.
3. Replace root README with the concise overview.
4. Update package navigation and audit coverage.
5. Run documentation audit, source/package link checks, and Debug/Release tests.

### Invariants

- Public interfaces and shared state are untouched.
- Functional behavior and rendered output are unchanged.
- Existing source and installed-package relative links resolve.
- Tycho-2 NonCommercial and HYG share-alike notices remain accurate and prominent where required.
- No unique build/runtime/tool instruction is lost without an equivalent destination.

### Rollback Plan

The baseline is committed at `6200b93` and clean except this session's discovery artifact. Revert the documentation/test edits to restore the original README; no runtime migration or data rollback is needed.

### Acceptance Criteria

- Root README is approximately 100 lines or fewer while retaining overview, requirements, quick start, launch, documentation, repository, and license navigation.
- Detailed instructions have a dedicated destination and no contradictory stale content is introduced.
- Source and extracted-package documentation links resolve, including `docs/BUILDING.md`.
- Documentation/string/license audits and full Debug/Release CTest pass.
- No runtime, public interface, schema, shader, or asset changes.

### Approval

Phase 0 discovery was approved by the user's "proceed". This Phase 1 contract is the scope authority for Phase 2 after its explicit checkpoint approval.
