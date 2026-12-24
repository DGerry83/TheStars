# Decision Log — TheStars

## Decided by the User

| Decision | Rationale |
|---|---|
| Project name is **TheStars**. | Established by the project directory and request context. |
| Produce a general C++ and HLSL library. | Reuse beyond KSP is the primary outcome. |
| Include catalog conversion tooling. | Existing HYG-to-binary scripts are part of the required product. |
| Include a standalone DirectX generator with Dear ImGui. | Supplies preview, generation, save/load, validation, profiling, and cubemap export outside a game. |
| Viewport navigation uses right-mouse-button look. | Explicit interaction requirement. |
| Duplicate the useful KSP starfield settings UI. | Preserves familiar generation and rendering controls. |
| Emphasize real stars and configurable presentation. | This is the product's primary value proposition. |
| Use FlyByWire, starting with its router. | Required development workflow. |
| Use Conventional Commits 1.0.0 and document them in `AGENTS.md`. | Required repository procedure. |

## Established During Phase 0

| Decision | Rationale |
|---|---|
| Git branch is `main`. | Explicit modern default for the new repository. |
| Remote is private repository `https://github.com/DGerry83/TheStars`. | Created with the authenticated GitHub account; visibility can be changed later. |
| Cinematic Shaders is a read-only source reference. | Avoids accidental changes to the existing KSP project. |
| No HYG CSV, binary catalog, shader binary, or Cinematic Shaders code has been copied yet. | Extraction scope, attribution, and behavior contracts must be specified first. |

## Proposed, Not Yet Approved

| Proposal | Reason / tradeoff |
|---|---|
| Keep a portable catalog/generation core, a D3D11 renderer, Python conversion tools, and a Win32/D3D11/Dear ImGui generator as separate components. | Makes the real-sky data and generation usable without Windows or a GPU while matching the requested standalone preview. |
| Preserve legacy `STRC` v6 import/export compatibility and define any replacement format separately. | Allows migration without silently changing existing catalogs. |
| Use CMake with presets, MSVC, and HLSL Shader Model 5.0 for the first backend. | Matches installed tools and the existing D3D11 implementation; other backends remain deferred. |
| Use MIT for original library code and retain CC BY-SA 4.0 for HYG-derived catalogs. | Matches the source repository's stated licensing; final license files still need review. |
| Treat apparent visual magnitude as the canonical brightness field. | Both the HYG converter and procedural generator supply apparent magnitude, despite an incorrect “absolute magnitude” comment in the shader. |

## Open Decisions

- Exact MVP boundary and initial release audience.
- Whether the first release must match Cinematic Shaders output pixel-for-pixel or only behaviorally.
- Public API shape: C++ only, stable C ABI, or both.
- Catalog format evolution and whether names/JSON sidecars belong in the initial library.
- Required export formats: PNG, DDS, EXR/HDR, and whether a packed cubemap is required in addition to six faces.
- Performance targets, maximum catalog size, supported GPU feature level, and profiling depth.
- Settings file format and UI layout/theme details.
