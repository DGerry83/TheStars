# Integration Contract: TheStars Implementation

## Date: 2026-12-24

## Chunk Map Reference

[CHUNK_MAP.md](CHUNK_MAP.md)

### Execution Order

Chunks in a named parallel group have no hard dependency on each other and own disjoint files. Every chunk also requires all prior milestones to be verified.

| Order | Chunk ID | Name | Why This Position | Parallel Group |
|---:|---|---|---|---|
| 1 | C01 | Verified bootstrap pipeline | Existing frozen build/package evidence | Done |
| 2 | C02 | Core result and math values | Common result/math contracts come first | - |
| 3 | C03 | Canonical catalog records | Catalog values precede validation | A |
| 3 | C05 | Settings and camera contracts | Independent of catalog records after C02 | A |
| 4 | C04 | Catalog invariant validation | Consumes C03 | B |
| 4 | C06 | Settings validation | Consumes C05 | B |
| 5 | C07 | Shared `STRC` golden codec | Cross-language binary contract precedes native codec | - |
| 6 | C08 | Native `STRC` codec | Consumes C07 fixtures and C03 records | - |
| 7 | C09 | Catalog/file repositories | Codec precedes repository | - |
| 8 | C10 | Catalog application use cases | Repository and Core validation precede use cases | - |
| 9 | C11 | HYG row transformation | Canonical catalog and binary fixture contract are stable | - |
| 10 | C12 | HYG conversion CLI | Row transform precedes CLI | - |
| 11 | C13 | Real-sky asset and validator | Converter produces the binary asset | - |
| 12 | C14 | Deterministic random sampling | Random foundation precedes population/generator | C |
| 12 | C15 | Galactic density field | Independent density foundation | C |
| 13 | C16 | Stellar population and color | Consumes C14 integer/random functions | - |
| 14 | C17 | Procedural catalog generator | All generation foundations complete | - |
| 15 | C18 | Recipe JSON persistence | Complete generated recipe contract exists | - |
| 16 | C19 | D3D11 public contract and resources | Core catalog/render settings are stable | - |
| 17 | C20 | Shader build and star splat HLSL | Public renderer/resource contract exists | - |
| 18 | C21 | Additive D3D11 star renderer | Shader blobs and resource factory exist | - |
| 19 | C22 | Minimal external renderer consumer | Renderer runtime is available | - |
| 20 | C23 | Classic composite and output options | Minimal renderer passes | - |
| 21 | C24 | Soft HDR bloom pipeline | Classic composite/fullscreen path exists | - |
| 22 | C25 | Renderer safety and PSF verification | All base render options exist | - |
| 23 | C26 | Cubemap face rendering | Complete renderer exists | E |
| 23 | C27 | WIC PNG encoder | Independent of face rendering | E |
| 24 | C28 | Cubemap export use case | Renderer and encoder interfaces exist | - |
| 25 | C29 | ImGui pin and Win32 shell | Library/export foundation complete | - |
| 26 | C30 | Capture-aware viewport input | Shell exists | F |
| 26 | C31 | Generator strings and visual style | ImGui is available | F |
| 26 | C32 | Settings/session persistence | Generator startup contracts are being established | F |
| 27 | C33 | Generator presenter and state projection | Persistence and catalog use cases exist | - |
| 28 | C34 | Dear ImGui starfield view | Presenter, strings, and shell exist | - |
| 29 | C35 | Worker generation pipeline | Generator and deterministic generator exist | - |
| 30 | C36 | Responsive generator authoring | Worker contract is tested | - |
| 31 | C37 | GPU timing and performance view | Renderer and UI exist | - |
| 32 | C38 | Benchmark runner and reporting | Statistics source exists | G |
| 32 | C39 | Native safety fault-injection audit | Renderer/timer implementations exist | G |
| 33 | C40 | Consumer and user documentation | All behavior is implemented | - |
| 34 | C41 | Release package and final acceptance | Documentation and features are complete | - |

### Stub / Scaffolding List

| Stub | Location | Replaced By | Remove In |
|---|---|---|---|
| `TheStarsCore` interface target | `CMakeLists.txt` | Concrete static Core library | C02 |
| `TheStarsApplication` interface target | `CMakeLists.txt` | Concrete static Application library | C10 |
| `TheStarsD3D11` interface target | `CMakeLists.txt` | Concrete static D3D11 library | C19 |
| Empty-directory `.gitkeep` markers | Planned source/asset/test directories | Real files in owning chunks | Owning chunk; packaging exclusion remains valid |
| Runtime feature stubs | None | Sequential foundations replace the need for stubs | Not applicable |

### Inter-Chunk Contracts (Locked)

| Contract Element | Definition | Owner | Consumers |
|---|---|---|---|
| `Result<T>` / `Error` | Expected failures carry stable codes and contextual fields without throwing across public API | C02 | All native chunks |
| Math/color values | Finite explicit-unit vectors, colors, Euler values | C02 | All native chunks |
| `Catalog` snapshot | Immutable records/metadata with origin-qualified source IDs | C03 | C04, C07-C10, C17-C28 |
| Catalog validation | Validated catalog is required before publication | C04 | C09-C10, C17 |
| Settings descriptors | Section 9 defaults/ranges/units define validation and UI metadata | C05 | C06, C17-C18, C21-C25, C32-C36 |
| `STRC` binary contract | Explicit little-endian v4-v6 offsets and 48-byte records with golden fixtures | C07 | C08, C11-C13 |
| `ICatalogRepository` | Checked load/save/metadata/enumerate results | C09 | C10 and generator |
| Atomic file contract | Temporary write, checked close, atomic replacement, overwrite guard | C09 | C18, C27-C28, C32 |
| Active catalog publication | Only validated immutable snapshots become active | C10 | C22, C33-C36 |
| Converter API | Typed HYG rows produce canonical records plus line diagnostics | C11-C12 | C13 |
| PCG/integer hash contract | Fixed integer behavior defines algorithm version 1 | C14 | C16-C17 |
| Generation functions | Pure density/population/color queries feed one generator | C15-C16 | C17 |
| Recipe JSON | Complete generation values plus schema/algorithm versions | C18 | C28, C32-C36 |
| Public D3D11 API | Caller-owned device/context/target, explicit catalog/settings/camera, owner-thread calls | C19 | C20-C28, C37-C39 |
| Shader blobs | Stable names, entry points, registers, constant layouts, SM 5.0 | C20 | C21, C23-C24 |
| Scoped D3D11 state | Every touched state restores on every return | C21 | C22-C28, C37-C39 |
| `ICubemapRenderer` | Fixed-orientation face render returns checked pixels | C26 | C28 |
| `IImageEncoder` | Atomic PNG write from checked pixels | C27 | C28 |
| Generator view state | Passive ImGui view receives read-only state and emits presenter actions | C33 | C34-C36 |
| Worker request IDs | Only newest request may publish; cancellation is cooperative | C35 | C36 |
| `RenderStatistics` | Fixed pass measurements include validity flags | C37 | C38-C40 |

### Build/Test Sequence

| After Chunk / Group | Verification |
|---|---|
| C01 | Existing frozen bootstrap evidence remains baseline |
| C02 | Core static target compiles; math/result tests pass; existing CTest passes |
| A / B | Focused catalog/settings tests and complete Debug CTest pass |
| C07 | Python golden binary tests pass |
| C08 | Native golden/negative/round-trip tests pass |
| C09 / C10 | Repository/use-case tests, Debug/Release builds, package consumer pass |
| C11 / C12 | Python synthetic and CLI tests pass |
| C13 | Full RealSky validation, Debug/Release tests, license/asset inspection pass; first user-testable tools checkpoint |
| C / C16 / C17 / C18 | Golden generation, repeated-process, recipe, concurrency-relevant unit tests pass |
| C19 / C20 | D3D11 static target/package and shader compilation pass |
| C21 / C22 | Runtime known-star/overlap/state tests and external sample pass |
| C23 / C24 / C25 | Parameterized render, PSF, state, device, rollback, and allocation checks pass |
| E / C28 | Face/seam/readback, PNG decode, export failure/atomic tests pass |
| C29 / F / C33 / C34 | Shell, input, strings/style, persistence, presenter, interactive UI acceptance pass |
| C35 / C36 | Worker race/cancellation tests and responsive interactive authoring pass |
| C37 / G | Timing validity, benchmark report, native fault-injection/leak/allocation checks pass |
| C40 | Documentation, link, API-comment, and string inventory checks pass |
| C41 | Full clean Debug/Release/package verification and all 28 design acceptance criteria pass |

### Rollback Plan

- Record `git status` and the current commit before every chunk.
- If a chunk fails, revert only files listed in that chunk's contract; preserve completed chunk artifacts and tests.
- If a contract disagreement appears, stop before code changes and obtain a parent ruling through `IMPEDIMENTS.md`.
- If a downstream chunk exposes an upstream defect, stop the sequence, fix the owning upstream chunk, and rerun its gate before continuing.
- Restore interface-target scaffolding only if converting it broke the build and the concrete target must be postponed.
- Binary assets are regenerated from checked tooling rather than restored through manual edits.
- Do not modify frozen gate wording. Record evidence in progress/integration/final-audit artifacts.
