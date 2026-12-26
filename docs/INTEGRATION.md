# TheStars Consumer Integration Guide

TheStars is a C++20 library for rendering real-sky `STRC` catalogs and deterministic procedural starfields on Direct3D 11. The external rendering API lives in public headers under `include/TheStars/Core` and `include/TheStars/D3D11` and is compiled into static libraries (`TheStarsCore` and, on Windows, `TheStarsD3D11`). It is not header-only and has no KSP, Unity, or game-engine dependency.

Related guides: [Generator user guide](GENERATOR.md), [Catalogs and tools](CATALOGS.md), [Performance and benchmarks](PERFORMANCE.md), [Validation and string inventory](VALIDATION.md), and the build-tree [MinimalD3D11 example README](../examples/MinimalD3D11/README.md). Code license: [LICENSE](../LICENSE). Data licenses: [DATA_LICENSE.txt](../DATA_LICENSE.txt) and [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## 1. CMake Targets and Package Layout

### 1.1 Installed package targets (`find_package`)

After `cmake --install <build-dir> --config Release --prefix <prefix>` (`cmake/packaging.cmake`), the CMake package is at `<prefix>/lib/cmake/TheStars/TheStarsConfig.cmake`. Configure with `-DCMAKE_PREFIX_PATH=<prefix>` (or `-DTheStars_DIR=<prefix>/lib/cmake/TheStars`). In the release binary archive `TheStarsGenerator-0.1.0-win-x64.zip`, the extracted top-level folder `TheStarsGenerator-0.1.0-win-x64/` **is** `<prefix>` (it directly contains `lib/cmake/TheStars/`, `bin/`, `lib/`, `include/`, `assets/`, `docs/`, `examples/`, and `tools/`), and its root `README.md` is package-specific `cmake/PackageREADME.md`.

Exported imported targets in `TheStarsTargets.cmake`:

| Imported target | Kind | Public link interface (`INTERFACE_LINK_LIBRARIES`) | Public include dir | Notes |
|---|---|---|---|---|
| `TheStars::Core` | Static library | none (standard library only) | `${_IMPORT_PREFIX}/include` | C++20 (`cxx_std_20`). Domain types, math, validators, `ProceduralCatalogGenerator`, recipes/settings structs |
| `TheStars::Application` | Static library | `"TheStars::Core"` | **None in install interface** (only `$<BUILD_INTERFACE:.../src>` in `CMakeLists.txt:30-34`; `src/Application` headers are not installed) | Archive installed and links `TheStars::Core`; its C++ headers (`BenchmarkRunner`, repositories interfaces, presenter) are source-tree-only. External renderer consumers link `TheStars::Core` and `TheStars::D3D11` |
| `TheStars::D3D11` | Static library | `"TheStars::Core;d3d11;dxgi"` | `${_IMPORT_PREFIX}/include` | Caller-owned D3D11 renderer (`D3D11Renderer`, `RenderTarget`, `RenderStatistics` forwarding header) |
| `TheStars::TheStarsGenerator` | Imported executable | — | — | Reference generator executable at `<prefix>/bin/TheStarsGenerator.exe` |

Not exported as imported targets in `TheStarsTargets.cmake` today:
- **`TheStars::Infrastructure` (`TheStarsInfrastructure`)**: declared with `EXPORT_NAME Infrastructure` in `CMakeLists.txt` but **omitted** from `thestars_install_targets` in `cmake/packaging.cmake:9-15`. Its headers live under `src/Infrastructure` with build-only `$<BUILD_INTERFACE>` include directories (`CMakeLists.txt:50-53`), so `StrcCatalogRepository`, `WindowsFileSystem`, and JSON repositories are **source-tree-only** facilities, not installed consumer APIs. `nlohmann/json` is used privately inside `TheStarsInfrastructure` and never appears in exported `INTERFACE_LINK_LIBRARIES`.
- **`TheStarsGenerate` and `TheStarsBenchmark` executables**: installed into `<prefix>/bin/` (`packaging.cmake:26-31`) without `EXPORT TheStarsTargets`, so invoke them by path rather than CMake imported target names.
- Internal `TheStars::Testing::*` functions declared in `include/TheStars/D3D11/D3D11Renderer.h` (`namespace Testing` block) are **internal test-only fault-injection seams** (marked in the header comment). Do not call them in external applications; they are unsupported for production use.

Source vs installed `include/` headers: 21 public headers are installed under `<prefix>/include/TheStars/Core` (18 headers) and `<prefix>/include/TheStars/D3D11` (3 headers).

### 1.2 Build-tree targets (`add_subdirectory` / source tree)

In the repository build (`CMakeLists.txt`), non-ALIAS target names are `TheStarsCore`, `TheStarsApplication`, `TheStarsInfrastructure`, `TheStarsD3D11` (Windows only), with ALIAS targets `TheStars::Core`, `TheStars::Application`, `TheStars::Infrastructure`, `TheStars::D3D11`. Adding the repository as a subdirectory (`add_subdirectory(path/to/TheStars)`) enables linking `TheStars::Infrastructure` for STRC v4–v6 binary loading via `StrcCatalogRepository` over `WindowsFileSystem` (plus `StrcReader`/`StrcWriter` codec access) and JSON recipe/session/settings repositories.

### 1.3 Toolchain and dependencies

- Windows 10/11 x64 for D3D11 and generator; MSVC with C++20 (Visual Studio 18 2026 with supplied presets); CMake `3.28+`; Windows SDK `10.0.22621+` (verified here on `10.0.26100.0`).
- C++20 required (`INTERFACE_COMPILE_FEATURES cxx_std_20`). Public headers use `std::optional`, `std::span` (C++20), `std::numbers`, `std::filesystem`, and `Microsoft::WRL::ComPtr` (in `D3D11ResourceFactory` internal headers; public `D3D11Renderer` headers use raw non-owning `ID3D11Device*`/`ID3D11DeviceContext*`/`ID3D11RenderTargetView*` pointers and `std::unique_ptr` ownership).
- `TheStars::Core` has zero third-party dependencies. `TheStars::D3D11` links `TheStars::Core`, `d3d11`, and `dxgi` and embeds build-time `fxc`-compiled shader blobs (`cmake/shaders.cmake`), so consumers do not compile HLSL at runtime. The renderer does not link Dear ImGui, WIC (`windowscodecs`), `ole32` (beyond system D3D11 loader defaults), Python, or `nlohmann/json`.
- Pinned private versions: Dear ImGui `v1.93.1` (`1ddd7ee13d12cf2663ca175141e38398fab39711`, private to `TheStarsGenerator`); nlohmann/json `v3.12.0` (`55f93686c01528224f448c19128836e7df245f72`, private to `TheStarsInfrastructure`). For offline source-tree builds pass `-DFETCHCONTENT_SOURCE_DIR_IMGUI=<path> -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=<path> -DFETCHCONTENT_FULLY_DISCONNECTED=ON` (note `thestars_acquire_nlohmann_json()` runs at top-level configure even when building only Core/D3D11).

## 2. Complete External `find_package` Integration Path (Clean Directory, Core + D3D11 Only)

This sample links only installed `TheStars::Core` and `TheStars::D3D11` targets (no `TheStars::Infrastructure`), creates a procedural catalog with Core's `ProceduralCatalogGenerator`, renders to a caller-owned offscreen RTV on a caller-owned device and immediate context, exercises statistics/profiling/cubemap calls, and releases the renderer before releasing caller D3D11 objects. It writes no files and does not read or write `%APPDATA%`.

Verified procedure (from a clean directory in Git Bash, with `<install-prefix>` pointing at a Release `cmake --install` prefix and CMake 3.28+ on `PATH` or set to VS18 `cmake.exe`):

```bash
# 1. Install TheStars from the repository root (writes <install-prefix> only):
cmake --install build/windows-msvc --config Release --prefix "<install-prefix>"

# 2. From a clean external source directory containing CMakeLists.txt and main.cpp below:
cmake -S <consumer-src-dir> -B <consumer-build-dir> -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH="<install-prefix>"
cmake --build <consumer-build-dir> --config Release

# 3. Run from a clean arbitrary working directory (no relative asset or CWD dependencies):
"<consumer-build-dir>/Release/external_consumer.exe"
```

Expected exit code is `0`, stderr empty, and exact stdout line (deterministic counts — no timing values in printed line):

```text
EXTERNAL_CONSUMER_OK catalogStars=50000 renderedFrameSeq=6 facePixels=262144
```

`CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.28)
project(TheStarsExternalConsumer LANGUAGES CXX)

find_package(TheStars 0.1 REQUIRED CONFIG)

add_executable(external_consumer main.cpp)
target_compile_features(external_consumer PRIVATE cxx_std_20)
target_link_libraries(external_consumer PRIVATE TheStars::Core TheStars::D3D11)
if(MSVC)
    target_compile_options(external_consumer PRIVATE /W4 /permissive- /EHsc)
endif()
```

`main.cpp`:

```cpp
#include <TheStars/Core/Camera.h>
#include <TheStars/Core/GenerationSettings.h>
#include <TheStars/Core/Image.h>
#include <TheStars/Core/ProceduralCatalogGenerator.h>
#include <TheStars/Core/RenderSettings.h>
#include <TheStars/Core/RenderStatistics.h>
#include <TheStars/D3D11/D3D11Renderer.h>
#include <TheStars/D3D11/RenderTarget.h>

#include <d3d11.h>
#include <wrl/client.h>

#include <iostream>
#include <memory>

int main()
{
    using Microsoft::WRL::ComPtr;

    // 1. Caller-owned D3D11 device and immediate context (feature level 11_0).
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION,
                                 device.GetAddressOf(), nullptr, context.GetAddressOf())))
    {
        device.Reset();
        context.Reset();
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                     D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION,
                                     device.GetAddressOf(), nullptr, context.GetAddressOf())))
        {
            std::cerr << "D3D11CreateDevice failed for both HARDWARE and WARP\n";
            return 1;
        }
    }

    // 2. Caller-owned render-target texture and RTV; keep both alive for every Render.
    constexpr std::uint32_t width = 1280;
    constexpr std::uint32_t height = 720;
    D3D11_TEXTURE2D_DESC texDesc{};
    texDesc.Width = width;
    texDesc.Height = height;
    texDesc.MipLevels = 1;
    texDesc.ArraySize = 1;
    texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texDesc.SampleDesc.Count = 1;
    texDesc.Usage = D3D11_USAGE_DEFAULT;
    texDesc.BindFlags = D3D11_BIND_RENDER_TARGET;

    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> rtv;
    if (FAILED(device->CreateTexture2D(&texDesc, nullptr, texture.GetAddressOf())) ||
        FAILED(device->CreateRenderTargetView(texture.Get(), nullptr, rtv.GetAddressOf())))
    {
        std::cerr << "Failed to create caller RTV\n";
        return 1;
    }
    const TheStars::RenderTarget target{rtv.Get(), width, height};
    const float clearColor[4] = {0.0F, 0.0F, 0.0F, 1.0F};

    // 3. Build a catalog with Core only (no STRC repository / Infrastructure needed).
    TheStars::GenerationRecipe recipe{};
    recipe.Settings.Count = 50000;
    auto catalogResult = TheStars::ProceduralCatalogGenerator::Generate(recipe);
    if (!catalogResult.HasValue())
    {
        std::cerr << "Generate failed: " << catalogResult.Error().Message << '\n';
        return 1;
    }

    // 4. Create caller-owned renderer on the owner thread.
    auto createResult = TheStars::D3D11Renderer::Create(device.Get(), context.Get());
    if (!createResult.HasValue())
    {
        std::cerr << "D3D11Renderer::Create failed: " << createResult.Error().Message << '\n';
        return 1;
    }
    std::unique_ptr<TheStars::D3D11Renderer> renderer = std::move(createResult).Value();

    if (renderer->ResizeTarget(width, height).HasError()) return 1;
    if (renderer->SetCatalog(catalogResult.Value()).HasError()) return 1;

    // 5. Render loop: caller clears RTV first (renderer never clears caller RTV).
    TheStars::RenderSettings settings{};  // Fresh struct defaults: Legacy 0.5 px, SoftHdr, ACES, sRGB.
    for (int frame = 0; frame < 6; ++frame)
    {
        context->ClearRenderTargetView(rtv.Get(), clearColor);
        const auto renderResult = renderer->Render(TheStars::Camera{}, settings, target);
        if (renderResult.HasError())
        {
            std::cerr << "Render failed code=" << static_cast<std::uint32_t>(renderResult.Error().Code)
                      << ": " << renderResult.Error().Message << '\n';
            return 1;
        }
    }

    // 6. Statistics and profiling controls (all owner-thread, nonblocking).
    const TheStars::RenderStatistics statsBefore = renderer->GetStatistics();
    if (!statsBefore.CountsValid || statsBefore.FrameSequence != 6 ||
        statsBefore.CatalogStarCount != catalogResult.Value().Size())
    {
        return 1;
    }
    if (renderer->IsGpuTimingEnabled() != true) return 1;  // Enabled by default.
    renderer->SetGpuTimingEnabled(false);
    if (renderer->IsGpuTimingEnabled() || renderer->GetStatistics().GpuTotalTimeValid) return 1;
    renderer->SetGpuTimingEnabled(true);

    // 7. Cubemap face readback (fixed 90-degree face camera; leaves stats/geometry untouched).
    const auto faceResult = renderer->RenderCubemapFace(TheStars::CubemapFace::PositiveX, 256U, settings);
    if (faceResult.HasError() || !faceResult.Value().IsValid()) return 1;
    if (!(renderer->GetStatistics() == statsBefore)) return 1;

    // 8. Nonblocking ResetStatistics resets published statistics immediately to defaults.
    renderer->ResetStatistics();
    if (!(renderer->GetStatistics() == TheStars::RenderStatistics{})) return 1;

    // 9. Destruction order: renderer first, then caller context/texture/RTV/device via ComPtr RAII.
    renderer.reset();
    context->ClearState();

    std::cout << "EXTERNAL_CONSUMER_OK catalogStars=" << statsBefore.CatalogStarCount
              << " renderedFrameSeq=" << statsBefore.FrameSequence
              << " facePixels=" << faceResult.Value().Pixels.size() << '\n';
    return 0;
}
```

This exact `CMakeLists.txt` and `main.cpp` pair is extracted from this file and built and run from clean temporary directories during C40 verification (see `IMPEDIMENTS.md` and [VALIDATION.md](VALIDATION.md)).

## 3. Source-Tree STRC Catalog Loading Path

To load `STRC` v4–v6 `.bin` files from disk without writing your own decoder, build from a source checkout with `add_subdirectory` and link `TheStars::Infrastructure` in addition to `TheStars::Core` and `TheStars::D3D11` (`examples/MinimalD3D11/CMakeLists.txt:4` is a working example):

```cmake
add_subdirectory(path/to/TheStars)  # inside the enclosing project, or use repo presets
target_link_libraries(my_consumer PRIVATE TheStars::Core TheStars::D3D11 TheStars::Infrastructure)
```

```cpp
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
// ...
TheStars::WindowsFileSystem fileSystem;
TheStars::StrcCatalogRepository repository(fileSystem);
auto loaded = repository.Load(L"assets/catalogs/RealSky.bin");  // std::filesystem::path
if (loaded.HasValue())
{
    // loaded.Value() is a validated TheStars::Catalog (CatalogId{} from file; see section 5).
    // renderer->SetCatalog(loaded.Value());
}
```

`StrcCatalogRepository::Load` runs binary decode (`StrcReader`), full `CatalogValidator` checks, and origin-qualified `star.Id` uniqueness. It returns a plain `Catalog` by value (it does **not** publish to a `CatalogPublisher` or mint a runtime `CatalogId` — that happens in the Application `CatalogLoader`/`CatalogPublisher` used by the generator). `examples/MinimalD3D11` wraps this repository in a 6-line `CatalogFileLoader` adapter so renderer code itself only sees `Catalog`.

If you want your installed-package consumer to render stars from a bundled `.bin` without source-tree `Infrastructure`, either pre-convert catalog records to your own data format and build `Catalog`/`StarRecord` values in Core, or copy a minimal STRC decoder matching [CATALOGS.md](CATALOGS.md) (keep STRC data licenses and notices). `TheStars::Core` `ProceduralCatalogGenerator` generates catalogs without any file I/O.

## 4. Call Sequence and Parameter Contracts

All `D3D11Renderer` methods are **owner-thread only** and execute on the caller's **immediate context**. Deferred contexts are unsupported: `Create` rejects a non-immediate context (`GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE`) with `InvalidInput` and rejects a context belonging to a different `ID3D11Device` than the passed device (`D3D11Renderer::CreateInternal`).

Recommended sequence on one thread:

1. **Create `ID3D11Device` and immediate `ID3D11DeviceContext`** (`D3D11CreateDevice` feature level `11_0` or higher). Caller owns both and must keep them alive until after the renderer is destroyed.
2. **`D3D11Renderer::Create(device, immediateContext)`** -> `Result<std::unique_ptr<D3D11Renderer>>`. Allocates pre-created samplers/blend/raster/depth states, constant buffers, shaders, and GPU timer query ring (4 slots). Preallocated `Render` intermediate targets are **not** allocated until `ResizeTarget`. Failure returns `RenderInitializationFailed` or `DeviceRemoved` and no partial renderer object; device COM references are released on failure. GPU timing collection is enabled by default (`IsGpuTimingEnabled() == true`).
3. **Create caller render-target texture and RTV** (any format compatible with `ID3D11DeviceContext` render target binding that your D3D11 driver supports — generator uses `R8G8B8A8_UNORM`, benchmarks use `R8G8B8A8_UNORM`, `MinimalD3D11` and tests also use `R32G32B32A32_FLOAT`). Keep RTV and its texture alive during `Render`.
4. **`SetCatalog(const Catalog&)`**: validates with `CatalogValidator` (metadata/rotation bounds `[0, 360]` degrees, finite star fields, unit directions within `1e-4`, unique origin-qualified `star.Id` values, etc.). Uploads a structured buffer (`sizeof(GpuStarData)` stride) and SRV on `count > 0`, and preallocates ordered visibility flags, local prefixes, block totals, visible-index, and indirect-argument resources. All catalog and compaction resources commit only after complete creation succeeds. An **empty catalog (`Size() == 0`) is accepted** and clears GPU catalog buffers so subsequent `Render` calls draw zero stars. Calling `Render` **before any `SetCatalog`** also succeeds and draws zero stars (using internal state only). Non-removal factory failure preserves the previous catalog and returns `Failure` without latching; simulated device-removal HRESULTs latch `DeviceLost`. `SetCatalog` updates `Impl_->CatalogRotation` from `Metadata().Rotation` and sets `Statistics.CatalogStarCount` immediately on success (counts become marked `CountsValid` on the next successful `Render`).
5. **`ResizeTarget(uint32_t width, uint32_t height)`**: requires `width != 0` and `height != 0` (otherwise `InvalidInput` fields `"width"`/`"height"`). Allocates four internal intermediate render-target bundles (`HdrTarget` and `softFullBloomTarget` at full `width x height` `R11G11B10_FLOAT`; half-resolution `softTempTarget` and `softBlurTarget` at `max(1, width/2) x max(1, height/2)` `R11G11B10_FLOAT`), so **12 underlying D3D11 texture/RTV/SRV creations per full resize**. If all four intermediates already exist and `AllocatedHdrWidth == width && AllocatedHdrHeight == height`, skips reallocation and only updates `TargetWidth`/`TargetHeight` and dirty flags. Updates `TargetWidth`/`TargetHeight`/`HasTargetGeometry` and sets `Statistics` geometry flags on success (`TargetWidth`/`TargetHeight` in `GetStatistics()` are refreshed from the next successful `Render` — `Render` writes `Statistics.TargetWidth/TargetHeight`). Partial resize failure preserves prior intermediates and geometry. `ResizeTarget` catches `std::bad_alloc` and returns `RenderInitializationFailed` with field `"resizeTarget"` rather than throwing (`D3D11Renderer::ResizeTarget` catch block, C39 fix).
6. **Clear caller RTV before each `Render` if you want a clean background**: `context->ClearRenderTargetView(rtv, clearColor)`. The renderer **never clears the caller RTV**. Internal renderer clears its own HDR target to `{0,0,0,0}` per pass setup.
7. **`Render(const Camera&, const RenderSettings&, const RenderTarget&)`**: checks:
   - `target.Rtv != nullptr` (`InvalidInput` field `"target.Rtv"`),
   - `target.IsValid()` (`Width != 0 && Height != 0`), prior `ResizeTarget` done (`HasTargetGeometry`), all four intermediates allocated, and **`target.Width == Impl_->TargetWidth` and `target.Height == Impl_->TargetHeight`** (`InvalidInput` field `"target"`, message `"Render target dimensions must match prior ResizeTarget dimensions"`),
   - `target.Rtv` belongs to the same `ID3D11Device` as the renderer (`InvalidInput` field `"target.Rtv"`),
   - camera finite (`IsFinite()`), `VerticalFovRadians` finite in open interval `(0, pi)`, and basis orthonormal within `1e-4` tolerance (`RenderSettingsValidator.cpp:113-131`),
   - settings finite and within canonical `SettingDescriptor` bounds (`RenderSettingsValidator`).

   On success, renders and additively composites onto caller RTV, restores all captured caller D3D11 state, and updates statistics (`FrameSequence += 1`, target dimensions, `CatalogStarCount`, `CountsValid = true`, `VisibleStarCount` and `VisibleCountValid` per the visible-count refresh policy below, frame clock sample, deferred GPU timer commit/poll). On early failure after frame timing began, RAII guards abort frame timing without publishing partial GPU samples and restore D3D11 state.
8. **`GetStatistics()`**: owner thread, `noexcept`, zero heap allocation (trivial struct copy). See section 9 and [PERFORMANCE.md](PERFORMANCE.md).
9. **Profiling and visible-count controls**: `SetGpuTimingEnabled(bool)` / `IsGpuTimingEnabled()`, `SetMinimumVisibleCountRefreshInterval(double)` / `GetMinimumVisibleCountRefreshInterval()` (default `0.0`, finite `>= 0.0` ms; invalid values fail `InvalidInput` field `"minimumVisibleCountRefreshIntervalMs"` without changing policy or state), and `ResetStatistics()` — see section 9.
10. **Destruction**: destroy the renderer (`renderer.reset()` or scope exit) **before** releasing caller `ID3D11DeviceContext`/`ID3D11Device` if you follow strict parent-before-child lifetime hygiene (renderer holds `ComPtr` references internally, so caller refs are not released prematurely either way, but explicit `renderer.reset()` before `device.Reset()` is clean and deterministic). Also call `context->ClearState()` on teardown if desired.

## 5. Coordinates, Rotation, Pixels, and Cubemap Faces

### 5.1 Directions and basis

- Catalog `StarRecord::Direction` and `Camera::{Right,Up,Forward}` use a **right-handed 3D Cartesian basis**: `Right cross Up = Forward` (`Camera.h:9-16`, `Camera::IsOrthonormal`).
- Default `Camera{}` (`Camera.h:20-24`): `Right = (1,0,0)`, `Up = (0,1,0)`, `Forward = (0,0,1)`, `VerticalFovRadians = pi/3` (`60°` converted to radians). Stars in front of the camera satisfy `viewZ = dot(rotatedDirection, Forward) > kBehindCameraLimitZ` (`0.001` in `shaders/ShaderLayout.hlsli:30`). Negative-`Z` catalog directions with default camera are behind the camera; positive-`Z` points toward the viewer's forward direction.
- `Camera::VerticalFovRadians` is in **radians** in Core (`open interval (0, pi)` validated). `Camera` has no position/translation field — it is an orientation + vertical FOV camera (stars are at infinity along unit directions).

### 5.2 Catalog rotation (`EulerDegrees`, X then Y then Z)

- `CatalogMetadata::Rotation` is `EulerDegrees` in **degrees** (`MathTypes.h` (`EulerDegrees`)): `X` = tilt (rotation about +X, applied first), `Y` = yaw (about +Y, applied second), `Z` = roll (about +Z, applied last). Canonical `CatalogValidator` requires each component finite in `[0, 360]` degrees (`CatalogValidator.cpp:74-84`).
- Shader application (`shaders/StarSplat.vert.hlsl:3-25` `RotateCatalogDirection`): converts degrees to radians and applies `v1 = Rx(v)`, then `v2 = Ry(v1)`, then `v3 = Rz(v2)` (active right-handed matrix sequence `v' = Rz * Ry * Rx * v` on column vectors):
  - X: `y1 = y cosX - z sinX`, `z1 = y sinX + z cosX` (`x1 = x`).
  - Y: `x2 = x1 cosY + z1 sinY`, `z2 = -x1 sinY + z1 cosY` (`y2 = y1`).
  - Z: `x3 = x2 cosZ - y2 sinZ`, `y3 = x2 sinZ + y2 cosZ` (`z3 = z2`).
- CPU visible-star counting uses the matching rotation order before projection (`D3D11Renderer::Render` CPU visible-count pass) and caches `CachedVisibleCount`. With default interval `0.0` it recomputes whenever dirty or camera/settings/target changes; with a positive refresh interval only camera-only changes within the interval reuse the cache and set `VisibleCountValid = false` (never applied to GPU drawing, which uses ordered GPU compaction to draw only visible instances in original catalog order).
- **Rotation in `Render` vs `SetCatalog`**: `D3D11Renderer::Render` does **not** take a rotation parameter. It uses `Impl_->CatalogRotation`, which `SetCatalog` snapshots from `Catalog.Metadata().Rotation` (`Impl_->CatalogRotation = candidateRotation` in `SetCatalog`, passed to `StarSplatConstantsData` in `Render`). Therefore external consumers can change orientation in either of two ways:
  1. Rotate their `Camera` basis (`Right`/`Up`/`Forward`) with zero GPU catalog re-upload (the generator's interactive rotation slider approach — see below).
  2. Call `SetCatalog` with a `Catalog` copy whose `Metadata().Rotation` is updated (re-creates catalog buffer/SRV for `count > 0` and stores rotation even for `count == 0`).
- **Generator zero-reupload interactive rotation**: `syncCatalogUpload` in `src/Composition.cpp` calls `renderer->SetCatalog` only when the `ActiveCatalog` shared pointer changes, tracking `uploadedRotation` = `ActiveCatalog->Metadata().Rotation`. When view `Rotation_` differs, the generator renders with a compensated camera via `BuildCompensatedCamera(baseCamera, uploadedRotation, viewRotation)` (`src/Composition.cpp`): matrix `m = R(uploadedRotation) * transpose(R(viewRotation))` multiplied into `baseCamera.{Right, Up, Forward}`. This keeps rotation sliders zero-upload (`rotationFrameUploadsAdded = 0` in smoke metrics).
- **Export rotation**: six-face export via `D3D11Renderer::RenderCubemapFace` applies `Metadata().Rotation` of the catalog currently in the renderer (cubemap calls `Render`, which uses `Impl_->CatalogRotation`). When generator view rotation differs from baked catalog rotation, `runExportWithRotation` temporarily calls `SetCatalog(BuildCatalogWithRotation(active, viewRotation))`, runs synchronous export, and restores the prior renderer catalog via RAII `ScopedRendererCatalogRestore` before returning (then subsequent normal viewport `Render` needs no extra re-upload).

### 5.3 `ViewportCameraState` (degrees in generator shell)

`include/TheStars/Core/Camera.h:63-96` defines the generator-facing `ViewportCameraState`:
- Fields in **degrees**: `YawDegrees` (default `0`, positive yaw turns from `+Z` toward `+X` around `+Y`), `PitchDegrees` (default `0`, positive pitch tilts toward `+Y`), `VerticalFovDegrees` (default `60.0F`).
- `ToCamera()` converts yaw/pitch/FOV from degrees to radians (`deg * pi/180`) and builds `Right = (cosYaw, 0, -sinYaw)`, `Forward = (sinYaw cosPitch, sinPitch, cosYaw cosPitch)`, `Up = Forward cross Right`, `VerticalFovRadians = VerticalFovDegrees * pi/180` — orthonormal right-handed result (`Right cross Up = Forward`).
- Generator input bounds (`Win32InputRouter.h:19-23` and `.cpp:382-386`): FOV clamped to `[1.0°, 100.0°]` (superseding older spec text `20–100°`), wheel multiplicative factor `0.95` per notch (inward `fov * 0.95^n`, outward `fov / 0.95^|n|`; `60°` inward notch gives `57°`); pitch clamped `[-89°, +89°]`; yaw wrapped to `[-180°, 180°)` on set; look sensitivity `0.125°` per pixel. Canonical `camera.verticalFov` descriptor (`SettingDescriptor.cpp:191`) is `[1.0, 100.0]` default `60.0`.

### 5.4 Pixel coordinates and readback layout

- Pixel coordinates have **top-left origin**: `x` increases right (`0..Width`), `y` increases downward (`0..Height`).
- Star projection in `shaders/StarSplat.vert.hlsl:98-103`: `ndcX = viewX / (viewZ * tan(fovY/2) * aspect)`, `ndcY = viewY / (viewZ * tan(fovY/2))`; `centerPx.x = (ndcX * 0.5 + 0.5) * W`, `centerPx.y = (0.5 - ndcY * 0.5) * H`. Positive `viewY` (along `Camera.Up`) maps to smaller top-left `y` (higher on screen).
- Star flux model (`shaders/StarSplat.vert.hlsl` (`pow(10.0f, -0.4f * star.ApparentMagnitude)`)): relative magnitude flux `10^(-0.4 * ApparentMagnitude)` multiplied by linear `Color` and `exp2(Exposure)` (`Exposure` in EV stops).
- `RenderCubemapFace` returns `ImagePixels` (`Width`, `Height`, `Pixels` `std::vector<float>`): **top-left-origin, tightly packed row-major RGBA floats**, RGB composited on black with opaque alpha `1.0` (`IsValid()` requires `Pixels.size() == Width*Height*4`). For `Render` itself, pixel layout readback is whatever the caller's RTV/staging texture format specifies — renderer does not read back caller RTV during `Render`.

### 5.5 Cubemap faces (`RenderCubemapFace` and export suffixes)

`CubemapFace` enum values (`include/TheStars/Core/Image.h:9-17`) and fixed 90° vertical-FOV square face bases (`kCubemapBases` in `src/Infrastructure/Rendering/D3D11/D3D11Renderer.cpp`, order matches `CubemapFace` enum `0..5`; `kExportFaces` and suffixes order `PX, NX, PY, NY, PZ, NZ` in `src/Application/Export/ExportCoordinator.cpp`):

| `CubemapFace` | Enum value | Export suffix / filename token | `Forward` | `Up` | `Right` |
|---|---:|---|---|---|---|
| `PositiveX` | 0 | `PX` | `(1, 0, 0)` | `(0, 1, 0)` | `(0, 0, -1)` |
| `NegativeX` | 1 | `NX` | `(-1, 0, 0)` | `(0, 1, 0)` | `(0, 0, 1)` |
| `PositiveY` | 2 | `PY` | `(0, 1, 0)` | `(0, 0, 1)` | `(-1, 0, 0)` |
| `NegativeY` | 3 | `NY` | `(0, -1, 0)` | `(0, 0, -1)` | `(1, 0, 0)` |
| `PositiveZ` | 4 | `PZ` | `(0, 0, 1)` | `(0, 1, 0)` | `(1, 0, 0)` |
| `NegativeZ` | 5 | `NZ` | `(0, 0, -1)` | `(0, 1, 0)` | `(-1, 0, 0)` |

All six satisfy `Right cross Up = Forward` (right-handed) and use `VerticalFovRadians = pi/2` (`90°`) and a square target `faceSize x faceSize` with source `+Y` orientation correction applied per header comment.

`RenderCubemapFace(face, faceSize, settings)` constraints:
- Valid `face` `0..5` (else `InvalidInput` field `"face"`); `faceSize` must be one of `256, 512, 1024, 2048, 4096` (else `InvalidInput` field `"faceSize"`).
- Latched `DeviceLost` returns `DeviceRemoved` immediately; settings validated by `ValidateSettingsForRender`.
- Temporarily swaps viewport intermediates (`ResizeTarget(faceSize, faceSize)`), allocates temporary `R32G32B32A32_FLOAT` face render-target texture/RTV and staging texture (`cubemap.faceTarget`, `cubemap.faceRtv`, `cubemap.staging`), suppresses timing (`SuppressTiming = true`), renders via `Render` with the face camera into the face texture, copies to staging and maps read synchronously (`D3D11_MAP_READ`), and copies rows into tightly packed `Pixels`.
- Returns `Failure(ReadbackFailed)` with field `"staging"` if staging `Map` fails (unless removal HRESULT/reason -> `DeviceRemoved`), and `ReadbackFailed` field `"pixels"` on `bad_alloc` pixel buffer failure.
- RAII `ScopeExitGuard` restores all saved viewport intermediates, target dimensions, visibility cache fields, and **exact `Statistics` value** on every exit path (RAII `restoreViewport` guard in `RenderCubemapFace`), so cubemap export never alters `GetStatistics()`, timer ring state, or caller D3D11 state (`D3D11RenderStateScope` outer scope).
- Fails with `DeviceRemoved` (and latches `DeviceLost`) if rendering or map reports device removal; `TrackResult` latches `Impl_->DeviceLost` on any `ErrorCode::DeviceRemoved` returned through `trackResult` (`trackResult` lambda in `RenderCubemapFace`).

## 6. Render Settings, Star Sizing, Bloom, and Output Options

### 6.1 `RenderSettings` fields, defaults, and API bounds

`include/TheStars/Core/RenderSettings.h` struct defaults vs canonical `SettingDescriptor` API bounds (`src/Core/Catalog/SettingDescriptor.cpp:169-179`). Generator sliders use UI bounds where they differ (`UiMinimum`/`UiMaximum`):

| C++ field | Type | C++ struct default (`RenderSettings{}`) | API canonical range (`SettingDescriptor`) | Generator UI slider range (display units) | Description |
|---|---|---|---|---|---|
| `Exposure` | `float` | `3.0F` | `-2.0` to `8.0` EV | `-2.0` to `8.0` EV | Applied once into linear HDR star flux as `2^Exposure` |
| `SizeMode` | `StarSizeMode` (`Angular=0`, `Legacy=1`) | `StarSizeMode::Legacy` | enum `{0, 1}` (`Legacy` default) | options `Angular (arcminutes)` / `Legacy (pixels)` | Star PSF sigma unit interpretation |
| `AngularSigma` | `float` | `1.0F` arcmin | `1.0` to `2.0` arcmin | `1.0` to `2.0` arcmin (shown in Angular mode) | Optical angular Gaussian PSF kernel sigma |
| `LegacyPixelSigma` | `float` | `0.5F` px | `0.5` to `4.0` px | `0.5` to `4.0` px (shown in Legacy mode) | Fixed screen-space Gaussian PSF kernel sigma |
| `BloomThreshold` | `float` (linear) | `0.08F` | `0.0` to `0.1` linear | display `0.0` to `10.0` (`display = linear * 100`, `BloomThresholdToUi`/`FromUi`) | HDR threshold for bloom contribution; note linear API max `0.1` corresponds to UI display `10.0` |
| `BloomIntensity` | `float` (linear) | `0.5F` | `0.0` to `2.0` linear | display `0.0` to `2.0` (`display = sqrt(2*linear)`, `BloomIntensityToUi`; `FromUi = display^2 * 0.5`) | Bloom contribution strength; linear default `0.5` displays as `1.0` |
| `Bloom` | `BloomMode` (`Classic=0`, `SoftHdr=1`) | `BloomMode::SoftHdr` | enum `{0, 1}` (`SoftHdr` default) | `Classic (Spiky)` / `Soft HDR` | Bloom pipeline selection |
| `Tonemapping` | `ToneMapping` (`Off=0`, `ACES=1`) | `ToneMapping::ACES` | enum `{0, 1}` | `Off` / `ACES` | Applied in composite before output transform (`AcesFilmic` curve in `shaders/ClassicComposite.hlsl:4-12`) |
| `Output` | `OutputTransform` (`Linear=0`, `Srgb=1`) | `OutputTransform::Srgb` | enum `{0, 1}` | `Linear` / `sRGB` | `Linear` leaves linear color; `Srgb` applies standard sRGB OETF (`c <= 0.0031308 ? 12.92c : 1.055*c^(1/2.4) - 0.055`) |
| `ExtinctionPreview` | `float` | `0.0F` | `0.0` to `2.0` | `0.0` to `2.0` | Manual preview multiplier `1/(1+strength)` when `strength > 0`, else `1.0` (`ClassicComposite.hlsl:59-66`); **not** an atmosphere simulation; no extinction toggled by `Off` Bloom/Tone modes |
| `DimmingPreview` | `float` | `0.0F` | `0.0` to `2.0` | `0.0` to `2.0` | Manual glare/planetary-dimming preview multiplier `1/(1+strength)` when `strength > 0`, else `1.0`; multiplies linear color in both Classic and Soft composites (`shaders/ClassicComposite.hlsl:77`, `shaders/SoftComposite.hlsl:50`); `0` = Off |

`RenderSettings::IsFinite()` checks all 8 float fields for finiteness; full validation also checks enum membership and descriptor bounds (`RenderSettingsValidator`). Note the `BloomThreshold` UI slider (`0..10` display) maps to linear `0..0.1` which matches the canonical API bound `0..0.1` linear; if you construct `RenderSettings` in C++ directly, keep `BloomThreshold <= 0.1F` (do not pass `10.0` linear) to avoid `Render` returning `InvalidSettings` (`ValidateFloatSetting` checks against canonical `Minimum`/`Maximum`).

### 6.2 Legacy fixed-pixel vs Angular optical sizing (PSF kernel, not physical disk)

Stars in real-sky and procedural catalogs are modeled as unresolved point sources. The renderer draws a screen-space quad around each projected star and evaluates a **normalized 2D Gaussian PSF kernel** in `shaders/StarSplat.pixel.hlsl`:

`psf(r) = exp(-0.5 * (x^2 + y^2) / sigmaPx^2) / (2 * pi * sigmaPx^2)` (multiplied by star color flux; output alpha is `0.0` so additive blending does not change destination alpha).

This Gaussian is a **rendering PSF (point-spread function) kernel width**, describing optical/screen point spread — it is **not a star's physical disk diameter or physical stellar radius** (real stars' disks are orders of magnitude below a pixel).

- **Legacy mode** (`StarSizeMode::Legacy`): `rawSigma = LegacyPixelSigma` in **pixels**, independent of camera FOV and viewport height (except the shared pixel clamp). It stays fixed in screen pixels during multiplicative FOV zoom. Fresh generator sessions default to `SizeMode = Legacy` and `LegacyPixelSigma = 0.5F` px (`RenderSettings.h:40-42`, `SettingDescriptor.cpp:170,172`). Existing saved sessions restore their stored `Render` settings (including saved `SizeMode`/`LegacyPixelSigma`/`AngularSigma`) from `session.json` schema version `1` unchanged. `RenderSettings{}` C++ struct defaults also use `Legacy` and `0.5F`.
- **Angular mode** (`StarSizeMode::Angular`): converts optical angular kernel sigma from arcminutes to pixels using target height and vertical FOV (`shaders/StarSplat.vert.hlsl` `ComputeSigmaPixels`):
  `angularSigmaPx = AngularSigmaArcmin * (kStarSplatPi / 10800.0f) * TargetSize.y / (2.0f * tan(VerticalFovRadians * 0.5f))`
  where `kStarSplatPi = 3.14159265f` and `kArcminPerRadian = 10800.0f` (`shaders/ShaderLayout.hlsli:25-26`): `pi / 10800` is the exact radians-per-arcminute factor (`180°` = `10800` arcminutes spans `pi` radians). Then `rawSigma = angularSigmaPx`.
- **Shared kernel clamp and quad extent** (`shaders/ShaderLayout.hlsli:27-30`): both modes clamp final `sigmaPx` to `[0.5, 100.0]` pixels (`kMinSigmaPixels = 0.5f`, `kMaxSigmaPixels = 100.0f`; non-finite sigma falls back to `0.5f`), and draw a quad of half-extent `3.5 * sigmaPx` (`kPsfFootprintSigmas = 3.5`). Consequently, extreme FOV zoom clamps the *rendered* kernel to `0.5 px` minimum and `100 px` maximum. `AngularSigma` API/UI slider range is `1.0–2.0` arcmin by descriptor, while `LegacyPixelSigma` range is `0.5–4.0` px.

### 6.3 Bloom and composite options

- **`BloomMode::Classic`** (`Classic (Spiky)`): classic composite pipeline; active GPU timing passes are `StarSplat` (including its internal HDR clear) and `Composite` (`D3D11GpuTimer::ActiveMaskForMode`, `D3D11GpuTimer.cpp:58-66`). Supports `BloomIntensity == 0` as well as `> 0` (`D3D11Renderer.h:60-63`). In Classic, inactive Soft passes have `PassGpuTimeValid[p] = false` and `PassGpuTimeMs[p] = 0.0`.
- **`BloomMode::SoftHdr`** (`Soft HDR`): uses half-resolution prefilter/blur intermediates whose half-resolution blurred bloom is sampled directly by `SoftComposite` at the same UV with the linear sampler (Upscale folded into `Composite`; no separate full-resolution bloom target or upscale draw — `D3D11Renderer.h` class `Render` doc comment). With `BloomIntensity > 0`, five of the six declared `RenderPass` values (`StarSplat`, `BloomPrefilter`, `HorizontalBlur`, `VerticalBlur`, `Composite`) are active in the GPU timing mask (`0x2F`). With `BloomIntensity == 0.0F` (and `BloomMode::SoftHdr`), the zero-intensity fast path skips Soft prefilter and horizontal/vertical blur work and keeps `SoftComposite` for correct output transforms and preview factors: the active GPU timing pass mask is `StarSplat` + `Composite` only (`0x21`), and `BloomPrefilter`/`HorizontalBlur`/`VerticalBlur` have `PassGpuTimeValid == false` and `PassGpuTimeMs == 0.0` (`expectedActive=false`, zero samples in `BenchmarkRunner`, whose `ExpectedPassActive` now also checks `scenario.Settings.BloomIntensity`). In that fast path `SoftComposite` binds `HdrTarget` at `t1` so its `* BloomIntensity` (`0`) bloom term is exact zero regardless of stale bloom intermediates. `RenderPass::Upscale` (value `4`, retained for source compatibility) is always inactive (`PassGpuTimeValid[4] == false`, `PassGpuTimeMs[4] == 0.0`, omitted from Performance tab and zero samples). Custom benchmark runs can select Soft intensity via `--custom --bloom-intensity <0..2>` (`referenceGrade=false`).
- **`ToneMapping` (`Tonemapping` field)** and **`OutputTransform` (`Output` field)**: independently selectable (`Off`/`ACES` and `Linear`/`Srgb`, `D3D11Renderer.h` class `Render` doc comment). `Off` + `Linear` is the pure linear-HDR combination (used by `MinimalD3D11` and tests before CPU sRGB conversion for BMP preview). Consumers that already tonemap/encode their HDR pipeline should select `Off` + `Linear` to avoid double tonemapping/gamma (`DESIGN_SPEC` §10.3 principle). Choose the caller RTV format appropriate to linear vs sRGB output (e.g., `R8G8B8A8_UNORM` for sRGB-encoded output like generator/benchmarks; `R16G16B16A16_FLOAT` or `R32G32B32A32_FLOAT` for HDR linear).

## 7. State Restoration, Threading, and Lifetime Contracts

### 7.1 D3D11 caller state restoration

`D3D11Renderer::Render` constructs `D3D11RenderStateScope` (`src/Infrastructure/Rendering/D3D11/D3D11RenderStateScope.cpp`) before early parameter checks (start of `D3D11Renderer::Render`) and restores captured state via `Restore()` / destructor on every exit path (success and injected early failures verified by `S03` and C39 audit). Captured and restored state (`D3D11RenderStateScope.cpp` capture and `Restore`):

- Input assembler: input layout, primitive topology, vertex buffer slot 0 (`stride`/`offset`), index buffer (`format`/`offset`).
- Shaders: vertex shader and pixel shader (without class instances), VS constant buffer slot 0, PS constant buffer slot 0, PS sampler slot 0, VS and PS shader resource views in slots `0..15` (`kCapturedSrvSlots = 16` in `D3D11RenderStateScope.h:26`).
- Output merger: blend state (`Factor` and `SampleMask`), depth-stencil state (`StencilRef`), render targets/DSV (`D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT` RTVs restored via `OMSetRenderTargets`).
- Rasterizer: rasterizer state and viewports (`ViewportCount_` + `D3D11_VIEWPORT` array).

Restore sequence first unbinds render targets (`OMSetRenderTargets` with null RTVs), restores SRV bindings, blend/depth/raster/viewport states, and finally rebinds the caller's original RTVs/DSV — avoiding resource hazard bindings during restore (debug-layer audit `D01` recorded `0` ERROR and `0` CORRUPTION). `Render` does not flush or present the caller swapchain and does not change device removal flags or global D3D11 state (D3D11 immediate context state is inherently context-instance state).

### 7.2 Threading rules

- All `D3D11Renderer` public methods (`Create`, `SetCatalog`, `ResizeTarget`, `Render`, `RenderCubemapFace`, `GetStatistics`, `SetGpuTimingEnabled`, `IsGpuTimingEnabled`, `ResetStatistics`, destructor) are called on the **owner thread** that owns the immediate context. They are not safe to call concurrently from multiple threads on the same renderer.
- D3D11 immediate-context state is mutable and shared: do not call `Render` while another thread is issuing commands on the same immediate context. Deferred contexts are rejected by `Create` and not supported.
- Internal timer `NowMonotonicMs()` uses `std::chrono::steady_clock` on the owner thread; `D3D11GpuTimer` has zero global mutable state and does not spawn threads.

### 7.3 Error type (`Result<T>` and `Error`)

`include/TheStars/Core/Result.h`: methods return `Result<T>` with `HasValue()`, `HasError()`, `explicit operator bool()`, `Value()`, and `Error()`. Calling `.Value()` on a failure result or `.Error()` on a success result triggers `assert` in debug builds — **always check `HasValue()`/`HasError()` first**. Move with `std::move(result).Value()` to transfer a `std::unique_ptr` value.

`Error` (`include/TheStars/Core/Error.h`) fields: `Code` (`ErrorCode`), `Message` (`std::string`), optional `Path`, `Field`, `SourceLine`, `PlatformCode` (usually `HRESULT` as `int64_t` when set). `ErrorCode` values (`Error.h:10-28`):

| Value | Enum | Value | Enum |
|---:|---|---:|---|
| 1 | `InvalidInput` | 9 | `CsvEmpty` |
| 2 | `InvalidField` | 10 | `InvalidSettings` |
| 3 | `ValidationFailed` | 11 | `GenerationFailed` |
| 4 | `UnsupportedVersion` | 12 | `RenderInitializationFailed` |
| 5 | `IoError` | 13 | `DeviceRemoved` |
| 6 | `FileReadFailed` | 14 | `ReadbackFailed` |
| 7 | `FileWriteFailed` | 15 | `EncodingFailed` |
| 8 | `MalformedCatalog` | 16 | `Cancelled` |

### 7.4 Device loss and caller-directed recreation

- **Latching**: when a post-create operation fails with `ErrorCode::DeviceRemoved` (`HRESULT` `DXGI_ERROR_DEVICE_REMOVED`, `DXGI_ERROR_DEVICE_RESET`, or `DXGI_ERROR_DEVICE_HUNG` mapped to `DeviceRemoved` by `MakeCreationError`/`MakeHResultError` or timer `HasDeviceRemovedError`), renderer sets `Impl_->DeviceLost = true` and records `DeviceLostPlatformCode` (per-method `trackResult` lambdas). Non-removal errors such as `E_FAIL` or parameter `InvalidInput` do **not** latch (`S01`/`S05` verified).
- **Once latched**: subsequent `SetCatalog`, `ResizeTarget`, `Render`, `RenderCubemapFace`, and related renderer operations fail fast with `ErrorCode::DeviceRemoved` and message `"D3D11 renderer is in device-removed state; caller must recreate it"` (field `"device"`, `PlatformCode` preserved), without drawing or resurrecting state (`MakeDeviceLostLatchedError`).
- **Caller recovery procedure** (never resets a real GPU in-process):
  1. Stop calling methods on the failed renderer; destroy that `D3D11Renderer` instance (`renderer.reset()` / unique_ptr destruction).
  2. If the underlying device was genuinely removed (`device->GetDeviceRemovedReason()` failing with removal code), create a **new** `ID3D11Device` and immediate context via `D3D11CreateDevice` on an available adapter (hardware or WARP fallback per your app policy). For non-device-reset failure injection or transient path where device is still healthy, a fresh renderer on the same device/context also works (`S05` verified bit-identical reference pixels after simulated removal + destroy + fresh `D3D11Renderer::Create` on same device/context).
  3. Call `D3D11Renderer::Create(newDevice, newImmediateContext)` to obtain a fresh renderer; re-call `ResizeTarget(w, h)` and `SetCatalog(catalog)` (catalog CPU data remains yours — re-upload after recreation). Re-apply `SetGpuTimingEnabled(...)` preference if changed from default `true`. The generator shell also displays `Error.Message` in its error modal on removal failure (there is no automatic in-process device-reset API on `D3D11Renderer`).
- Real GPU device removal is never forced by library code. Internal `Testing::SetSimulatedRenderFailureForTesting` exists solely for automated fault tests.

## 8. `STRC` Runtime Catalog Identity vs Star-Record Identity

- A `Catalog` has a session/runtime `CatalogId` (`{uint64 High, Low}`, `Catalog.h:13-19`) and each `StarRecord` has an origin-qualified `SourceRecordId Id` (`{Origin, Value}`, `StarRecord.h:53-87`).
- STRC binary files **do not store `CatalogId`**. `StrcReader` returns `CatalogId{}` (`0,0`) (`StrcReader::Decode` return) and `StarRecord` `Id` reconstructed from origin and disk `hip` field (`SourceRecordId::FromLegacy`, `StrcReader.cpp:117`).
- Application `CatalogLoader` (`src/Application/Catalog/CatalogLoader.cpp`) validates via `CatalogPublisher::Publish` (`src/Application/Catalog/CatalogPublisher.cpp` `Publish`): when `catalog.Id()` is `{0,0}`, `CatalogPublisher` mints a **fresh nonzero runtime `CatalogId`** using `CatalogIdentityFactory::CreateId()` (nonzero high/low mixed from random seed and counter). Thus loading the same `.bin` file twice through the generator's loader produces the same star records and `star.Id` values (subject to §[CATALOGS.md](CATALOGS.md) STRC field round-trip rules) but **different runtime `CatalogId` values** on separate loads (generator re-loads files rather than reusing a stale runtime ID). In-session save (`SaveCatalogToPath`) builds `BuildSaveSnapshot()` preserving the in-memory `ActiveCatalog_->Id()` (`GeneratorPresenter::BuildSaveSnapshot`) and `Publisher_->Publish(toSave)` keeps that nonzero ID for the published snapshot.

## 9. Profiling API Summary

Full timing semantics and benchmark interpretation are in [PERFORMANCE.md](PERFORMANCE.md). Public `RenderStatistics` fields (`include/TheStars/Core/RenderStatistics.h:24-53`):

- Identity and counts: `FrameSequence` (cumulative successful `Render` count since creation/`ResetStatistics`, `0` after reset; `RenderCubemapFace` does not increment it), `CatalogStarCount`, `VisibleStarCount`, `CountsValid`, `VisibleCountValid`, `TargetWidth`, `TargetHeight`. `CountsValid` and `CatalogStarCount` are unaffected by interval reuse (`CountsValid` becomes true on first successful `Render` and `CatalogStarCount` always reflects the uploaded catalog size). `VisibleCountValid` defaults to `false` in `RenderStatistics{}` and is `false` after `SetCatalog`/`ResizeTarget`/interval-policy change/`ResetStatistics` until the next successful `Render`; after a successful `Render` it is `true` iff `VisibleStarCount` is freshly computed (or cached and already matching current camera/settings/target) and `false` when a positive refresh interval reused an older cached count for a camera-only change.

**Visible-count refresh policy (`SetMinimumVisibleCountRefreshInterval` / `GetMinimumVisibleCountRefreshInterval`)**:
- Default `0.0` ms preserves every-change recomputation (`VisibleCountValid = true` on every successful `Render`). Values must be finite and `>= 0.0`; negative, `NaN`, or `±inf` inputs fail `InvalidInput` with no state change. Changing the policy value marks visible count dirty/stale so the next `Render` computes a fresh count.
- With `intervalMs > 0`, monotonic `std::chrono::steady_clock` timestamps rate-limit **camera-only** recomputations (with zero steady heap allocation). First count, `SetCatalog`, `ResizeTarget`, `RenderSettings` changes, camera return to the last counted camera, and interval expiry (`elapsed >= intervalMs`) always yield a valid current count (`VisibleCountValid = true`). Other camera-only changes within the interval keep the previous computed value in `VisibleStarCount` and set `VisibleCountValid = false` (explicitly stale/reused, never a fabricated value).
- The **generator (`src/Composition.cpp`) selects `250.0 ms`** for interactive responsiveness; its Performance tab `Visible Stars` row is hidden while `!(CountsValid && VisibleCountValid)` so stale counts are never displayed. External consumers keep default `0.0` unless they opt in.
- `ResetStatistics()` sets `GetStatistics()` to `RenderStatistics{}` and forces a fresh count on the next `Render` regardless of interval. `RenderCubemapFace` suppresses internal visible-count work and preserves all count cache/timer/statistics fields (face pixels are identical under default and rate-limited policies). `BenchmarkRunner` uses default every-change policy on benchmark renderers and samples counts only when `snap.CountsValid && snap.VisibleCountValid` so benchmark reports never record an interval-reused count.
- CPU frame interval: `FrameTimeMs`, `FrameTimeValid`, `FramesPerSecond` — `std::chrono::steady_clock` interval between the pre-submission clock sample of consecutive **successful** `Render` calls (includes caller work between `Render` calls such as `Present`/vsync, UI, `SetCatalog` sync — **not** GPU duration and not isolated `Render` wall duration). Invalid (`false`, `0.0`) on first `Render` after create/reset and non-finite/`<= 0` intervals; continues updating when GPU timing is disabled.
- GPU timing: `GpuTotalTimeMs`, `GpuTotalTimeValid`, `PassGpuTimeMs[6]`, `PassGpuTimeValid[6]`, `GpuTimingsFrameSequence` (source `FrameSequence` of the retained published GPU set). `HasGpuTimings()` returns `GpuTotalTimeValid`.
- Generator-only CPU generation mapping: `CpuGenerationTimeMs` and `CpuGenerationTimeValid` stay `0.0`/`false` from `D3D11Renderer::GetStatistics()` itself; the generator's `RendererStatisticsSource` adapter populates them from presenter `LastGenerationElapsedMs` for the Performance tab (`README.md` GPU timing section, `IRenderStatisticsSource`).
- Controls:
  - `SetGpuTimingEnabled(false)`: nonblocking, stops query collection, drops pending tracking without draining/flushing, immediately clears published GPU timing fields/validity (`GpuTotalTimeValid = false`, `HasGpuTimings() == false`); `FrameTimeMs`/`FrameTimeValid`/`FrameSequence` unaffected.
  - `SetGpuTimingEnabled(true)`: re-enables query collection (if timer supported and not in `DeviceRemoved` error); next GPU samples still arrive asynchronously after a complete non-disjoint set is ready.
  - `ResetStatistics()`: nonblocking reset of timer and statistics (`GpuTimer.Reset()` and `Statistics = RenderStatistics{}`); next `Render` increments `FrameSequence` from `0` to `1` and is again invalid for `FrameTimeMs` on that first frame. `ResetStatistics` does not touch catalog, target geometry, or renderer validity.
  - Device-removal inside timer query readback (`GetData` returning removal HRESULT or failed `GetDeviceRemovedReason`) latches timer `DeviceRemovedError_` and causes `Render` to fail `DeviceRemoved` (pre-pass `Impl_->GpuTimer.HasDeviceRemovedError()` check in `D3D11Renderer::Render`). Non-removal query failures (`E_FAIL` etc.) disable GPU collection cleanly (`Supported_ = false`, published GPU values cleared) **without failing `Render`** (`HandleQueryFailure` + `Render` non-removal handling).

## 10. Minimal Checklist for External Callers

1. Link `TheStars::Core` and `TheStars::D3D11` from an installed package (`find_package(TheStars 0.1 REQUIRED CONFIG)`), or `TheStars::Infrastructure` additionally if building from source and using `StrcCatalogRepository`.
2. Create D3D11 device (feature level `11_0`) and **immediate** context on your chosen thread; pass both to `D3D11Renderer::Create`.
3. Create your own RTV/texture; call `ResizeTarget(w, h)` before `Render` and keep `RenderTarget{width, height}` matching the `ResizeTarget` dimensions.
4. Upload your `Catalog` with `SetCatalog` (or generate one with `ProceduralCatalogGenerator` from Core); call `SetCatalog` again if you change `Metadata().Rotation`.
5. Clear your RTV yourself before `Render`; choose `Off`+`Linear` if your own pipeline tonemaps/encodes.
6. Check `Result<T>::HasError()` before accessing `.Value()`; branch on `ErrorCode::DeviceRemoved` to destroy renderer and recreate on a valid device/context.
7. Keep `Render`/`GetStatistics` on one thread; read `GetStatistics()` freely with zero allocation; use `SetGpuTimingEnabled`/`ResetStatistics` for nonblocking profiling control.
8. Observe data licensing for real-sky files (`RealSky.bin` HYG CC BY-SA 4.0; expanded `hyg_v42_tycho2_*` files HYG CC BY-SA 4.0 + Tycho-2 CC BY-NC 3.0 IGO NonCommercial) — see [CATALOGS.md](CATALOGS.md) and [DATA_LICENSE.txt](../DATA_LICENSE.txt).
