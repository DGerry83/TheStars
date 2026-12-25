# TheStars Minimal D3D11 External Consumer Example

`TheStarsMinimalD3D11` is a small external-style C++20 consumer of TheStars' public Core and D3D11 renderer APIs. It creates its own D3D11 device, immediate context, render-target view (RTV), and staging texture, loads a checked `STRC` catalog, uploads it with `SetCatalog`, sizes geometry with `ResizeTarget`, renders additive stars with `Render`, reads back float linear pixels, verifies caller D3D11 state restoration, and writes a standard top-down 32-bit BMP.

The renderer API itself is header-only public `include/TheStars/Core` and `include/TheStars/D3D11` headers and links only `TheStars::Core` plus system `d3d11`/`dxgi` libraries through `TheStars::D3D11`. For this source-tree example, catalog file loading goes through a small local adapter (`CatalogFileLoader` in `main.cpp`) wrapping the source repository's `WindowsFileSystem` and `StrcCatalogRepository` (`TheStars::Infrastructure` static target). The example does not use `TheStarsGenerator`, Dear ImGui, WIC, DirectXTex, stb, or nlohmann/json.

## Build and Run

Build Debug or Release from the repository root in Git Bash (run the executable from the repository root when using default relative paths):

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug --target TheStarsMinimalD3D11
"$CMAKE" --build --preset windows-msvc-release --target TheStarsMinimalD3D11
```

Syntax:

```text
TheStarsMinimalD3D11 [catalog.bin] [output.bmp]
```

- Default input: `assets/catalogs/RealSky.bin` (relative to current working directory — run from the repository root).
- Default output: `build/minimal-realsky.bmp`.
- Zero user arguments uses both defaults; one user argument uses it as input with the default output; two user arguments set input and output explicitly. More than two arguments or an empty path argument exits with status `2` and prints usage to stderr.
- Input and output paths must refer to different files (an output path equal to the input path is refused with exit `1` so a catalog cannot be overwritten).
- Missing parent directories for the output BMP are created automatically. Any load/validation, expected-count, render, readback, state-restoration, or BMP write failure exits with status `1` and a diagnostic on stderr.

Example runs from the repository root:

```bash
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe assets/catalogs/RealSky.bin build/renderer-validation/RealSky.bmp
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe assets/catalogs/hyg_v42_tycho2_250k.bin build/renderer-validation/hyg_v42_tycho2_250k.bmp
./build/windows-msvc/Release/TheStarsMinimalD3D11.exe assets/catalogs/hyg_v42_tycho2_400k.bin build/renderer-validation/hyg_v42_tycho2_400k.bmp
```

## Render Settings and Coordinate Convention

- Output resolution is fixed at **1920 x 1080** for every run, matching caller `ResizeTarget(1920, 1080)` and caller `RenderTarget` dimensions.
- Device creation tries hardware D3D11 first (`D3D_DRIVER_TYPE_HARDWARE`, feature level 11_0) and falls back to WARP (`D3D_DRIVER_TYPE_WARP`); the chosen driver string is printed as `driver=`.
- Camera is the default C05 `Camera{}` (`Right=(1,0,0)`, `Up=(0,1,0)`, `Forward=(0,0,1)`, vertical FOV `60°` in radians); catalog rotation comes from `Catalog.Metadata().Rotation` (applied X then Y then Z by the C20/C21 shaders).
- Presentation settings required by the C21 guard: `ToneMapping = Off`, `OutputTransform = Linear`, `BloomMode = Classic`. `Exposure = 3.0` EV, `StarSizeMode = Legacy`, `LegacyPixelSigma = 1.0` px, `AngularSigma = 1.0` arcmin. Bloom passes are not applied in C21 (C23 adds bloom/presentation stages).
- Caller clears the target to opaque black `{0,0,0,1}` before `Render` (the renderer itself never clears). `Render` additively blends RGB (`ONE/ONE`) and preserves destination alpha.

## Checks and Console Output

Each successful run verifies and reports:

- Repository load via `StrcCatalogRepository` (which runs STRC decode and canonical `CatalogValidator` checks).
- For the three known asset filenames: exact star counts (`109400`, `250000`, `400000`), `492` heroes, non-procedural origin (`CatalogOrigin::Hyg`, `IsProcedural` STRC flag clear), and read-only metadata. Arbitrary other valid catalogs require `Size() > 0` and hero metadata matching actual hero flags.
- Nonzero `CatalogStarCount` and `VisibleStarCount`, positive non-background linear pixels (`r+g+b > 1e-4` over black background), `CountsValid == true`, expected `FrameSequence == 1`, timing validity flags still `false` (C21/C37 contract), and unchanged poisoned caller D3D11 state (viewports, blend/factor/mask, depth state/ref, raster, RTV/DSV, VS/PS shaders, VS CB0, VS SRVs, topology).

Printed local timing values (`loadMs`, `uploadMs`, `renderSubmitMs`, `renderAndReadbackMs`) are wall-clock measurements on the local machine with the selected driver. They are reported for inspection only and make no hardware-independent performance claims.

## BMP Format (Standard C++ Only)

Output BMP is written with standard C++ `std::ofstream` only:

- 14-byte `BITMAPFILEHEADER`: `bfType = 0x4D42` (`BM`), `bfSize = 54 + width*height*4` (`8,294,454` bytes at 1920x1080), `bfOffBits = 54`.
- 40-byte `BITMAPINFOHEADER`: `biSize = 40`, `biWidth = 1920`, **`biHeight = -1080`** (negative height = top-down row order, so file row 0 is the top row and matches top-left readback), `biPlanes = 1`, `biBitCount = 32`, `biCompression = 0` (`BI_RGB`), `biSizeImage = width*height*4` (`8,294,400` bytes), remaining fields `0`.
- Pixels stored little-endian B, G, R, A bytes per pixel (`rowStride = width*4`, already 4-byte aligned) with A byte fixed to `255` (opaque).
- Because GPU output is Off/Linear linear HDR, CPU display conversion clamps each linear channel to `[0,1]` and applies the standard sRGB OETF (`x <= 0.0031308 ? 12.92*x : 1.055*x^(1/2.4) - 0.055`) rounded with `std::lround(v * 255.0)`. This conversion is only for the human-viewable BMP; renderer output remains pure Off/Linear.

## Data Licenses (HYG and Tycho-2)

- `assets/catalogs/RealSky.bin` is HYG-only data under **Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0)** (Astronexus HYG Database v42, including ESA Hipparcos data).
- `assets/catalogs/hyg_v42_tycho2_250k.bin` and `assets/catalogs/hyg_v42_tycho2_400k.bin` combine **HYG v42 (CC BY-SA 4.0)** with non-Hipparcos **Tycho-2** rows. Tycho-2 is **Creative Commons Attribution-NonCommercial 3.0 IGO (CC BY-NC 3.0 IGO)** with a **NonCommercial restriction** — expanded catalogs are NOT CC BY-SA-only.
- Tycho-2 attribution: The Tycho-2 Catalogue, CDS VizieR `I/259/tyc2` (Hog E., Fabricius C., Makarov V.V., Urban S., Corbin T., Wycoff G., Bastian U., Schwekendiek P., Wicenec A.; references 2000A&A...355L..27H and 2000A&A...357..367H; https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259).
- Full notices and license obligations: `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, `assets/data/hyg_v42_tycho2_NOTICE.txt` (verbatim source notice), and `assets/data/Tycho2_ReadMe.txt`.

Validation runs write `build/renderer-validation/*.bmp` and `build/renderer-validation/validation-report.json` (ignored build outputs) which are kept for user inspection.
