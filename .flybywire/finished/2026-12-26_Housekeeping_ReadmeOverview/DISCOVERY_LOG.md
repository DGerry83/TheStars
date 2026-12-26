# Discovery Log: Root README Overview Cleanup
## Date: 2026-12-26
## Type: Housekeeping / Presentational Documentation

### Scope Definition

- Target only root `README.md`, dedicated documentation files, and documentation audit tests needed to preserve links/content.
- Preserve runtime behavior, public interfaces, assets, schemas, package behavior, and all existing validation evidence.
- User goal: root README provides an overview; detailed material lives in dedicated Markdown guides.

### Current Inventory

| Area | Current root README content | Appropriate destination |
|---|---|---|
| Project purpose/status | Useful concise introduction and current 0.1.0 status | Keep in root |
| Source design/agent links | Four source-workflow links | Keep compact or move development links to validation docs |
| Documentation guide links | Existing five guides plus tools/example links | Keep as primary navigation |
| Requirements/build/test | Machine-specific CMake paths, Debug/Release commands, offline FetchContent details | New `docs/BUILDING.md` or expanded validation guide |
| Generator usage | CLI exit codes, state restore, layout, save/unlock, PSF modes, controls | `docs/GENERATOR.md` |
| Async generation internals | Queue/publication/cancel/drain/state-machine details | `docs/GENERATOR.md` and integration guide |
| GPU timing internals | Ring/query/validity/frame definitions/statistics mapping | `docs/PERFORMANCE.md` |
| Benchmark CLI/report internals | Full option bounds, matrices, synchronization, statistics schemas | `docs/PERFORMANCE.md` |
| Catalog conversion/procedural CLI | Conversion examples, STRC recipe/CLI rules, offline generation builds | `docs/CATALOGS.md`, `tools/README.md`, `docs/BUILDING.md` |
| Repository layout/dependencies | Directory list and dependency pins | Short root layout; detail in `docs/BUILDING.md`/`docs/INTEGRATION.md` |
| Licensing | MIT, HYG, Tycho-2 NonCommercial and install scope | Keep short notice in root; full detail in `docs/CATALOGS.md`/notice files |

### Findings

- Root README has **276 lines** and reads like a combined user manual, integration guide, benchmark reference, and build guide.
- Existing dedicated guides already contain extensive corresponding material. Content should be deduplicated without deleting unique instructions.
- A concise root README should contain: purpose/features, current status, requirements, quick configure/build/test, generator launch, documentation index, brief repository overview, and licensing summary.
- A dedicated `docs/BUILDING.md` can absorb detailed build/dependency/offline instructions without mixing them into consumer API documentation.
- Package-specific `cmake/PackageREADME.md` must remain unchanged unless its links/content require corresponding synchronization. Package install rules for new docs must be updated if a new guide is added.

### Risk Classification

- **Presentational**: documentation organization, wording, links, and audit tests.
- **No Critical Path or runtime code targets**.

### Proposed Acceptance Criteria

- Root README becomes a concise overview/quick start (target roughly 100 lines or fewer, measured after edit).
- No unique operational detail is lost; detailed material is present in an appropriate dedicated guide.
- All source and installed-package links resolve, including any newly added guide.
- Existing documentation/string/license audits and Debug/Release tests pass.
- No runtime code, public interface, schema, catalog, shader, or asset behavior changes.

### Phase 0 Status

Discovery complete. Proposed scope is limited to documentation and audit coverage. Waiting for approval to proceed to Phase 1 triage/contract.
