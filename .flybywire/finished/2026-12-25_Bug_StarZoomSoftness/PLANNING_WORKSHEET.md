# Planning Worksheet: Sharp Point-Source Default and 1° Preview Zoom
## Date: 2026-12-25
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| `RenderSettings` | Per-session render value | `SizeMode`, `LegacyPixelSigma`, `AngularSigma`, bloom/output values | Consumed by presenter, renderer, session store | Session-persistent |
| `ViewportCameraState` | Per-session camera value | Yaw, pitch, vertical FOV degrees | Converted to Core `Camera`; consumed by input/router/session | Session-persistent |
| Star projection | One star/camera/target combination | Center, visibility, computed sigma | CPU helper mirrors GPU HLSL | Transient |
| Session schema | `session.schema.json` version 1 | Camera FOV minimum/maximum | Validates restored camera values | Persistent contract |

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|---|---|---|
| `RenderSettings` | Supplies Legacy 0.5-pixel point-source rendering defaults | Query |
| `SettingDescriptor` | Publishes the canonical 1–100° viewport FOV bounds | Query |
| `Win32InputRouter` | Applies multiplicative wheel zoom within canonical bounds | Command |
| `StarProjection` | Computes CPU projection/sigma matching the selected sizing mode | Query |
| `D3D11Renderer` | Renders the selected analytic Gaussian without texture magnification | Command |
| Session repository/schema | Restores valid 1–100° FOV values without changing schema version | Both |
| Generator tests | Verify defaults, zoom behavior, persistence, render parity, and existing workflows | Query |

### Step 3 — Data Flow

```text
[Fresh session] --> [RenderSettings defaults: Legacy / 0.5 px]
    --> [GeneratorPresenter] --> [D3D11Renderer] --> [Analytic fixed-pixel Gaussian]

[Mouse wheel notch] --> [Win32InputRouter: FOV *= 0.95 or / 0.95]
    --> [Clamp 1–100°] --> [ViewportCameraState] --> [Camera radians]
    --> [CPU projection + GPU shader] --> [Viewport]

[Existing session] --> [Schema v1 + validator: FOV 1–100°]
    --> [Restore saved camera and render preferences without migration]
```

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `Camera` / `ViewportCameraState` | Core | Value types | Renderer, input, session | Explicit orthonormal camera and FOV units |
| `RenderSettings` | Core | Value type | Presenter/renderer/session | Select analytic sizing mode and sigma |
| `IFileDialog` | Application | `Win32FileDialog` | Composition | Unchanged; protects prior folder-dialog fix |
| `D3D11Renderer::Render` | Public D3D11 | `D3D11Renderer` | Generator/external consumers | Caller-owned rendering contract unchanged |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure.
- [x] Application imports from Core only.
- [x] Infrastructure imports from Core and Application.
