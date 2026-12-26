# Planning Worksheet: Ordered GPU Visibility Compaction

## Date: 2026-12-26
## Type: Feature
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| Catalog GPU buffer | One per renderer catalog | 48-byte source records | Read by visibility CS and star VS | SetCatalog to replacement/teardown |
| Visibility/local-prefix buffers | One element per catalog star | Visibility bit and inclusive local prefix | Written by visibility pass, read by scatter | Preallocated at SetCatalog |
| Block totals | One per 256-star workgroup | Inclusive block totals after block scan | Written by visibility, scanned in place, read by scatter | Preallocated at SetCatalog |
| Visible indices | One uint capacity per catalog star | Ordered original catalog indices | Written by scatter, read by star VS | Preallocated at SetCatalog |
| Indirect arguments | Four uints | Vertex count, visible instance count, starts | Written by block scan, consumed by DrawInstancedIndirect | Preallocated at SetCatalog |

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|---|---|---|
| Visibility/scan CS | Evaluate existing culling and compute inclusive 256-element local prefixes | Command |
| Block-scan CS | Scan workgroup totals and write the indirect instance count | Command |
| Scatter CS | Place each visible original index at its deterministic global rank | Command |
| Star VS | Generate the existing quad for an indexed original catalog record | Command |
| Renderer | Own resources and issue the ordered GPU pipeline inside Star Splat timing | Command |
| State scope | Capture and restore caller CS/VS/PS bindings | Command |

### Step 3 — Data Flow

```text
Catalog + camera/settings -> visibility/local scan -> block scan -> ordered scatter -> indirect star draw -> existing HDR/composite
```

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| D3D11Renderer public API | include/TheStars/D3D11 | Existing renderer | Existing callers | Unchanged rendering contract |
| D3D11ResourceFactory | Internal infrastructure | Resource factory | Renderer | Checked COM resource creation and fault injection |
| Shader bundle | cmake/shaders.cmake | fxc | Renderer | Embedded compute bytecode |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure.
- [x] Application imports from Core only.
- [x] Infrastructure imports from Core and Application; all changes are Infrastructure/build/tests/docs.
