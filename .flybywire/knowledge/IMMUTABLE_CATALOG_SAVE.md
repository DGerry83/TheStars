# Immutable Catalog Save Pattern

When live edits are stored separately from an immutable catalog snapshot, Save must construct an explicit replacement snapshot rather than serializing the stale active object.

TheStars presenter Save/Save As therefore merges current rotation into copied metadata, preserves catalog ID/recipe/records/provenance, applies explicit unlock intent to persisted ReadOnly, writes through the repository first, and publishes only after repository success. Rotation dirtiness is tracked independently from an unsaved generated catalog so reverting rotation cannot clear that separate dirty state.

STRC does not persist runtime `CatalogId`; in-session saves preserve it, while a fresh disk reload mints a new runtime ID. Star-record IDs and catalog metadata are the reload-parity contract.

Verification and original UI workflow: `.flybywire/finished/2026-12-25_Bug_CatalogEditsNotSaved/`.
