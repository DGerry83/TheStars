# TheStars Minimal D3D11 External Consumer Example

`TheStarsMinimalD3D11` is a small C++20 consumer of TheStars' public Core and D3D11 renderer APIs. It creates its own D3D11 device, immediate context, render-target view (RTV), and staging texture, loads a checked `STRC` catalog, uploads it with `SetCatalog`, sizes internal targets with `ResizeTarget`, renders stars with `Render`, reads back float linear pixels, verifies caller D3D11 state restoration, and writes a standard top-down 32-bit BMP.

The renderer is compiled into the static library `TheStarsD3D11` (CMake target `TheStars::D3D11`) and uses public headers under `include/TheStars/Core` and `include/TheStars/D3D11`. `TheStars::D3D11` publicly links `TheStars::Core` plus system `d3d11` and `dxgi` libraries.

This source-tree example links three CMake targets (`examples/MinimalD3D11/CMakeLists.txt`):

```cmake
target_link_libraries(TheStarsMinimalD3D11 PRIVATE TheStars::Core TheStars::D3D11 TheStars::Infrastructure)
```

`TheStars::Infrastructure` is used **only** by this example's local file-loading adapter (`CatalogFileLoader` in `main.cpp`, wrapping `WindowsFileSystem` and `StrcCatalogRepository` from `src/Infrastructure/...`). It is a build-tree target and is **not** exported by `cmake --install` (`cmake/packaging.cmake`). External projects using an installed package via `find_package(TheStars)` link `TheStars::Core` and `TheStars::D3D11` and can generate or construct catalogs with `TheStars::Core` directly — see [docs/INTEGRATION.md](../../docs/INTEGRATION.md) for a clean-directory `find_package` example that does not use `TheStars::Infrastructure`. Neither path uses `TheStarsGenerator`, Dear ImGui, WIC, DirectXTex, stb, or nlohmann/json in renderer code.

## Build

Distribution scope: the binary release ZIP `TheStarsGenerator-0.1.0-win-x64.zip` ships this README, `CMakeLists.txt`, and `main.cpp` under `examples/MinimalD3D11/` as reference sample sources. Because `CMakeLists.txt` links source-only `TheStars::Infrastructure` for local `STRC` file loading, building this sample with `add_subdirectory`/presets requires the full source tree (from the source archive or repository checkout). For a standalone external consumer built only against an extracted binary package (`find_package(TheStars)` with `TheStars::Core` + `TheStars::D3D11`), use the complete sample in [docs/INTEGRATION.md](../../docs/INTEGRATION.md).

From the repository root (or extracted `TheStars-0.1.0-source/` source archive root) in Git Bash (CMake from Visual Studio 18 or CMake on `PATH`):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug --target TheStarsMinimalD3D11
"$CMAKE" --build --preset windows-msvc-release --target TheStarsMinimalD3D11
```

Outputs (with root preset `CMakePresets.json` runtime directory settings):

- Debug: `build/windows-msvc/Debug/TheStarsMinimalD3D11.exe`
- Release: `build/windows-msvc/Release/TheStarsMinimalD3D11.exe`

(`TheStarsMinimalD3D11` sets `RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"` in `examples/MinimalD3D11/CMakeLists.txt`; multi-config Visual Studio adds the configuration subdirectory `Debug/` or `Release/`.)

## Syntax and Arguments

```text
TheStarsMinimalD3D11 [catalog.bin] [output.bmp]
```

- Default input: `assets/catalogs/RealSky.bin` (**relative to current working directory**).
- Default output: `build/minimal-realsky.bmp` (**relative to current working directory**).
- Zero user arguments uses both defaults; one user argument uses it as input with the default output; two user arguments set input and output explicitly. More than two arguments or an empty path argument exits with status `2` and prints exact line `TheStarsMinimalD3D11 error: Usage: TheStarsMinimalD3D11 [catalog.bin] [output.bmp]` on stderr (stdout empty).
- Input and output paths must refer to different files (an output path equal to the input path is refused with exit `1` and stderr `TheStarsMinimalD3D11 error: Input catalog path and output BMP path must differ` so a catalog cannot be overwritten — verified file bytes unchanged).
- Missing parent directories for the output BMP are created automatically. Any load/validation, expected-count, render, readback, state-restoration, or BMP write failure exits with status `1` and a diagnostic on stderr.

### Example runs from repository root

```bash
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe assets/catalogs/RealSky.bin build/minimal-example/RealSky.bmp
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe assets/catalogs/hyg_v42_tycho2_250k.bin build/minimal-example/hyg_v42_tycho2_250k.bmp
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe assets/catalogs/hyg_v42_tycho2_400k.bin build/minimal-example/hyg_v42_tycho2_400k.bmp
```

Writing to `build/minimal-example/` avoids overwriting the retained C22 evidence files in `build/renderer-validation/`.

### Clean-directory run (arbitrary working directory, explicit paths)

From an arbitrary empty working directory, pass absolute (or explicitly relative) paths to both arguments — do not rely on CWD-relative defaults (running zero-arg from a directory without `assets/catalogs/RealSky.bin` exits `1` with `Catalog repository Load(assets/catalogs/RealSky.bin) failed [code=6]: Failed to open file for reading [path=assets/catalogs/RealSky.bin] [platformCode=3]` on stderr):

```bash
# Git Bash, starting from any fresh writable working directory (example under the repo's ignored build/ tree):
mkdir -p build/minimal-clean-run-cwd && cd build/minimal-clean-run-cwd
REPO_ROOT="$(pwd)"  # run from your TheStars source checkout root
"$REPO_ROOT/build/windows-msvc/Release/TheStarsMinimalD3D11.exe" \
  "$REPO_ROOT/assets/catalogs/RealSky.bin" \
  "$(pwd)/RealSky.bmp"
```

Substitute `REPO_ROOT` with your checkout path on other machines. Any clean writable directory works the same way as long as both input and output arguments are passed explicitly.

## Render Settings and Coordinate Convention

- Output resolution is fixed at **1920 x 1080** for every run: internal caller render-target texture format is `DXGI_FORMAT_R32G32B32A32_FLOAT`, and caller calls `ResizeTarget(1920, 1080)` and passes `RenderTarget{Rtv, 1920, 1080}` to `Render`.
- Device creation (`D3D11_CREATE_DEVICE_BGRA_SUPPORT`, feature level `11_0`) tries `D3D_DRIVER_TYPE_HARDWARE` first and falls back to `D3D_DRIVER_TYPE_WARP`; the chosen driver string is printed as `driver=HARDWARE` or `driver=WARP`.
- Camera is the default `Camera{}` (`Right = (1,0,0)`, `Up = (0,1,0)`, `Forward = (0,0,1)`, `VerticalFovRadians = pi/3` = `60°` vertical FOV in radians, right-handed basis with `Right cross Up = Forward`). Catalog rotation comes from `Catalog.Metadata().Rotation` (Euler degrees applied X then Y then Z by `RotateCatalogDirection` in `shaders/StarSplat.vert.hlsl`).
- `RenderSettings` field assignments in `main.cpp` (`examples/MinimalD3D11/main.cpp` around lines 496–502):

  ```cpp
  TheStars::RenderSettings settings{};
  settings.Exposure = 3.0F;
  settings.SizeMode = TheStars::StarSizeMode::Legacy;
  settings.LegacyPixelSigma = 1.0F;
  settings.AngularSigma = 1.0F;
  settings.Tonemapping = TheStars::ToneMapping::Off;
  settings.Output = TheStars::OutputTransform::Linear;
  settings.Bloom = TheStars::BloomMode::Classic;
  ```

  Other fields keep `RenderSettings{}` defaults (`BloomThreshold = 0.08F`, `BloomIntensity = 0.5F`, `ExtinctionPreview = 0.0F`, `DimmingPreview = 0.0F`). Note exact struct member names: `Tonemapping` (enum `ToneMapping`), `Output` (enum `OutputTransform`), and `Bloom` (enum `BloomMode`). Current `D3D11Renderer::Render` supports both `Classic` (including `BloomIntensity == 0`) and `SoftHdr` bloom pipelines; this example uses `Classic` with default linear `BloomIntensity = 0.5` and `BloomThreshold = 0.08` and overrides the fresh-`0.5 px` Legacy sigma default to `LegacyPixelSigma = 1.0` px for its star profile. `LegacyPixelSigma` is a Gaussian PSF kernel width in pixels for unresolved point sources, not a physical stellar disk diameter.
- `Tonemapping = Off` and `Output = Linear` mean the renderer applies no ACES curve and no sRGB OETF, so the `R32G32B32A32_FLOAT` readback contains linear HDR values (`Exposure = 3.0` applied once as `2^3 = 8` multiplier into the linear HDR target).
- Caller clears the target RTV to opaque black `{0,0,0,1}` **before** `Render` (the renderer itself never clears the caller RTV). `Render` blends additively into RGB and writes alpha `0.0` contributions so destination alpha is preserved.

## Checks and Console Output

Each successful run verifies and reports:

- Repository load via `StrcCatalogRepository` (which runs STRC decode and canonical `CatalogValidator` checks).
- For **every** catalog: `Size() > 0` and `meta.HeroCount` equals the actual count of `star.IsHero()` records (`main.cpp:392-404`). Additionally, for the three known asset filenames (`RealSky.bin`, `hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`): exact star counts (`109400`, `250000`, `400000`), `492` heroes (`HeroCount`), `meta.Origin == CatalogOrigin::Hyg` (`StrcReader` maps non-procedural STRC flags to `CatalogOrigin::Hyg` and procedural flags to `CatalogOrigin::Procedural`), `meta.ReadOnly == true`, and `meta.HasCustomName == true` (`main.cpp:405-421`).
- `CatalogStarCount == catalog.Size()` and nonzero, `VisibleStarCount > 0 && <= catalog.Size()`, `CountsValid == true`, positive non-background linear pixels (`r+g+b > 1e-4` over black background), `FrameSequence == 1`, and unchanged poisoned caller D3D11 state (`CallerStateSnapshot`: 2 RTVs, DSV, blend/factor/mask, depth state/ref, raster state, up to 4 viewports, VS/PS shaders, VS CB0, 4 VS SRVs, input layout, primitive topology, VB0 stride/offset).
- First-frame timing flags (`main.cpp` check after its single `Render`): `stats.FrameTimeValid == false`, `stats.CpuGenerationTimeValid == false`, `stats.GpuTotalTimeValid == false`, and `stats.HasGpuTimings() == false`. GPU timing collection is enabled by default on new renderers (`IsGpuTimingEnabled()` returns `true`), but the first `Render` has no previous frame sample for `FrameTimeMs` and no completed non-disjoint deferred GPU query set yet to publish. (To exercise published GPU timings in your own loop, render multiple frames with sync between submissions; see [docs/PERFORMANCE.md](../../docs/PERFORMANCE.md).)

Successful runs print one `RESULT` line containing space-separated fields in this order:

```text
RESULT input=<path> output=<path> driver=<HARDWARE|WARP> width=1920 height=1080 stars=<n> heroes=<n> origin=<enum int> catalogStars=<n> visibleStars=<n> nonBackgroundPixels=<n> frameSequence=1 countsValid=1 stateRestored=1 loadMs=<ms> uploadMs=<ms> renderSubmitMs=<ms> renderAndReadbackMs=<ms> bmpBytes=8294454
```

followed by one or two data-license lines (`Data licenses: ...`, plus `Expanded catalog license: ...` when an expanded 250k/400k asset filename is used).

Printed local timing values (`loadMs`, `uploadMs`, `renderSubmitMs`, `renderAndReadbackMs`) are wall-clock measurements on the local machine with the selected driver (`renderSubmitMs` is just the `Render` call; `renderAndReadbackMs` includes staging copy and synchronous `Map` readback). They are reported for inspection only and make no hardware-independent performance claims.

## BMP Format (Standard C++ Only)

Output BMP is written with standard C++ `std::ofstream` only:

- 14-byte `BITMAPFILEHEADER`: `bfType = 0x4D42` (`BM`), `bfSize = 54 + width*height*4` (`8,294,454` bytes at 1920x1080), `bfOffBits = 54`.
- 40-byte `BITMAPINFOHEADER`: `biSize = 40`, `biWidth = 1920`, **`biHeight = -1080`** (negative height = top-down row order, so file row 0 is the top row and matches top-left readback), `biPlanes = 1`, `biBitCount = 32`, `biCompression = 0` (`BI_RGB`), `biSizeImage = width*height*4` (`8,294,400` bytes), remaining fields `0`.
- Pixels stored little-endian B, G, R, A bytes per pixel (`rowStride = width*4`, already 4-byte aligned) with A byte fixed to `255` (opaque).
- Because GPU output is Off/Linear linear HDR, CPU display conversion clamps each linear channel to `[0,1]` and applies the standard sRGB OETF (`x <= 0.0031308 ? 12.92*x : 1.055*x^(1/2.4) - 0.055`) rounded with `std::lround(v * 255.0)`. This conversion is only for the human-viewable BMP; renderer output remains Off/Linear.

## Retained Repository Validation Evidence (Do Not Overwrite When Inspecting)

Historical C22 validation runs recorded three BMPs (`RealSky.bmp`, `hyg_v42_tycho2_250k.bmp`, `hyg_v42_tycho2_400k.bmp`, each `8,294,454` bytes) and `validation-report.json` under `build/renderer-validation/` (ignored build outputs kept for user inspection). Write new runs to another output directory (such as `build/minimal-example/`) if you want to preserve those retained files.

## Data Licenses (HYG and Tycho-2)

- `assets/catalogs/RealSky.bin` is HYG-only data under **Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0)** (Astronexus HYG Database v42, including ESA Hipparcos-associated data; source <https://github.com/astronexus/HYG-Database>; license <https://creativecommons.org/licenses/by-sa/4.0/>). It has no Tycho-2 NonCommercial restriction.
- `assets/catalogs/hyg_v42_tycho2_250k.bin` and `assets/catalogs/hyg_v42_tycho2_400k.bin` combine **HYG v42 (CC BY-SA 4.0)** with non-Hipparcos **Tycho-2** rows. Tycho-2 is **Creative Commons Attribution-NonCommercial 3.0 IGO (CC BY-NC 3.0 IGO)** with a **NonCommercial restriction** — expanded catalogs are **not CC BY-SA-only**.
- Tycho-2 attribution: The Tycho-2 Catalogue, CDS VizieR `I/259/tyc2` (Hog E., Fabricius C., Makarov V.V., Urban S., Corbin T., Wycoff G., Bastian U., Schwekendiek P., Wicenec A.; references `2000A&A...355L..27H` and `2000A&A...357..367H`; <https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259>; license <https://creativecommons.org/licenses/by-nc/3.0/igo/>).
- Full notices and license obligations: [DATA_LICENSE.txt](../../DATA_LICENSE.txt), [THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md), verbatim [hyg_v42_tycho2_NOTICE.txt](../../assets/data/hyg_v42_tycho2_NOTICE.txt), and verbatim [Tycho2_ReadMe.txt](../../assets/data/Tycho2_ReadMe.txt).
