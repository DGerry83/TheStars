# Planning Worksheet: Catalog Rotation and Unlock Persistence
## Date: 2026-12-25
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| `Catalog` snapshot | Existing `CatalogId` | Immutable metadata, star records, recipe version | Active in presenter/publisher and serialized by repository | Persistent/shared immutable |
| Presenter rotation draft | Active catalog context | Current X/Y/Z degrees | Used for live camera compensation; merged into save snapshot | Session/transient until save |
| Unlock state | Active catalog context | `ProtectionUnlocked_` and metadata `ReadOnly` | Explicit unlocked save clears persisted protection | Transient intent/persistent result |
| Dirty state | Active catalog context | Unsaved catalog snapshot plus rotation-difference flag | Projected to view; cleared on successful save/load | Transient |
| Catalog list entry | File path | Cached metadata | Updated after successful save when path is listed | Transient UI cache |

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|---|---|---|
| `GeneratorPresenter` | Coordinates current catalog edits and persistence intentions | Both |
| `CatalogSaver` | Forwards the explicitly constructed save snapshot to the repository | Command |
| `CatalogPublisher` | Validates and publishes the saved immutable snapshot on the owner thread | Command |
| `StrcCatalogRepository` | Atomically writes the supplied catalog metadata and records | Command |
| `Composition` | Uploads only the changed saved snapshot and applies consistent rotation compensation | Command |
| Presenter regression tests | Verify edit/save/reload/protection/failure behavior through public presenter actions | Query |

### Step 3 — Data Flow

```text
[Rotation control] --> [Presenter Rotation_ + RotationDirty_]
    --> [Live camera compensation, unchanged]

[Save intention] --> [Build same-ID catalog with current Rotation_]
    --> [ReadOnly = existing flag AND NOT explicit ProtectionUnlocked_]
    --> [CatalogSaver / repository atomic write]
    --success--> [CatalogPublisher::Publish]
    --success--> [ActiveCatalog_ = published snapshot; dirty flags cleared]
    --success--> [Composition snapshot upload; live pixels remain consistent]

[Repository failure] --> [Previous ActiveCatalog_/publisher/path/protection/dirty state preserved]
```

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `ICatalogRepository::Save` | Application | `StrcCatalogRepository` | `CatalogSaver` | Atomic checked catalog persistence |
| `CatalogPublisher::Publish` | Application | Concrete publisher | Presenter/Composition | Immutable active snapshot publication |
| `D3D11Renderer::SetCatalog` | Public D3D11 | `D3D11Renderer` | Composition | Upload changed saved snapshot without per-frame rotation uploads |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure.
- [x] Application imports from Core only.
- [x] Infrastructure imports from Core and Application.
