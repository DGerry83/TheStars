# Chunk Contract: Release Package and Final Acceptance

## Plan: TheStars Implementation
## Date: 2026-12-26
## Chunk ID: C41
## Advances Milestone: M12

### Scope

- Complete install/package layout, package-safe documentation links, changelog/release metadata, clean extracted runtime validation, and all 28 design acceptance criteria.
- Produce local source/binary release artifacts without publishing a GitHub release or changing repository visibility.
- Run the final clean Debug/Release, external consumer, license, documentation, native, and package audits. This is the final chunk.

### Inputs (must exist before starting)

- C40 documentation/images/audits are complete; C39 native audit and C38 full hardware reference reports pass.
- C40 recorded package issues: docs absent from install, installed root README source-only links, package layout reconciliation, and final AC26/AC27 verification.
- Current version is 0.1.0; remote remains private unless the user separately chooses publication.

### Outputs (must be created/changed)

- Minimal `cmake/packaging.cmake` and package metadata/README changes for a complete relocatable package.
- Current `CHANGELOG.md` and any release manifest/checklist tooling needed for reproducible verification.
- Clean local `build/release/TheStarsGenerator-0.1.0-win-x64.zip` plus checksums and acceptance report; source archive if useful for clean-source validation.
- `IMPEDIMENTS.md` final raw evidence and completed progress/chunk map by the implementation lead.

### Required Package Contents

- `bin/TheStarsGenerator.exe`, `TheStarsGenerate.exe`, `TheStarsBenchmark.exe`.
- Public headers, static libraries, and relocatable CMake package config/targets.
- Required assets/catalogs/config/data notices; preserve exact catalog bytes.
- `docs/` guides and real generator images, package-valid README, examples, and relevant documented tool files.
- `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md` with full pinned MIT texts, and `CHANGELOG.md`.
- No build outputs, caches, credentials, local IDE state, temporary captures, `.git`, or workflow-session archives in the binary package.
- Tycho-2 NonCommercial data is included deliberately with prominent terms; do not silently remove required expanded assets to avoid the obligation.

### Required Acceptance Verification

- Perform a clean offline configure/build/test from a fresh source copy/archive using local pinned dependency checkouts. Debug and Release builds have zero errors and full CTest passes.
- Install Release, build/run the documented external `find_package` consumer from a clean directory, and run all three installed executables' documented version/smoke paths.
- Extract the final ZIP to a clean unrelated directory; run generator real-sky smoke, catalog generator round-trip, benchmark smoke, and documentation/link checks using only extracted contents and external isolated APPDATA/output paths.
- Verify every Markdown link in the extracted package resolves, required images are valid, and no source-only/absolute local-machine links are presented as package resources.
- Verify source/binary license notices, exact dependency pins, required files, clean paths, ZIP checksums, and absence of forbidden files.
- Build an evidence matrix for all 28 acceptance criteria (AC1–AC28) citing actual tests/reports/runtime results; any FAIL blocks final completion. Record environmental limitations explicitly rather than fabricating evidence.
- Confirm all C37-C40 evidence and retained artifacts remain preserved and real user APPDATA is unchanged. Existing known nonblocking UI/documentation observations are reported accurately without unrelated feature changes.
- Update final README/docs only where package behavior differs from C40 expectations. Do not modify historical frozen gates or approved design artifacts.

### Final Runtime Handoff

- Provide exact extracted-package generator and benchmark commands, package/checksum paths, final test counts, acceptance verdict, commit ID, and any residual known limitations.
- Commit and push verified changes to `origin/main` per project procedure. Do not publish a release or make the private repository public without separate explicit authorization.

### Rollback

- Revert C41 packaging/metadata/test changes and remove newly generated release artifacts. Preserve all C1-C40 runtime features and validation evidence.
