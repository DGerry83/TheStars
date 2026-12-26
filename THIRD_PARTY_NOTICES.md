# Third-Party Notices

This file is distributed with both source and binary/install trees (see `cmake/packaging.cmake`). Project code is MIT-licensed under `LICENSE`; data catalogs carry separate data licenses described in `DATA_LICENSE.txt`. Expanded packages that include Tycho-2-derived files are subject to CC BY-NC 3.0 IGO NonCommercial terms and are not CC BY-SA-only.

## Cinematic Shaders

TheStars adapts portions of the Cinematic Shaders starfield implementation.

- Project: Cinematic Shaders
- Copyright: 2026 DGerry83
- License: MIT; see `LICENSE`
- Provenance: adapted from the Cinematic Shaders source repository during project bootstrap (local source checkout path on the build machine is not a package dependency or runtime requirement)

## HYG Database / Astronexus

Real-sky catalogs are derived from HYG v42.

- Copyright: Astronexus (HYG Database)
- License: CC BY-SA 4.0 (<https://creativecommons.org/licenses/by-sa/4.0/>); see `DATA_LICENSE.txt`
- Source: <https://github.com/astronexus/HYG-Database>
- Applies to HYG-only `assets/catalogs/RealSky.bin` and the HYG-derived portions of expanded catalogs. HYG-derived catalogs remain subject to CC BY-SA 4.0 attribution and share-alike obligations.

## ESA / Hipparcos

The HYG source data includes data associated with ESA's Hipparcos mission, and the source project credits ESA and the Hipparcos satellite for star data.

## Tycho-2 Catalogue (I/259/tyc2)

Expanded `hyg_v42_tycho2_*` catalogs and `assets/data/hyg_v42_tycho2_400k.csv.gz` include non-Hipparcos Tycho-2 rows alongside HYG v42 rows.

- Source: The Tycho-2 Catalogue, CDS VizieR `I/259/tyc2` (<https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259>)
- Authors: Hog E., Fabricius C., Makarov V.V., Urban S., Corbin T., Wycoff G., Bastian U., Schwekendiek P., Wicenec A.
- References: `2000A&A...355L..27H` and `2000A&A...357..367H`
- License: Creative Commons Attribution-NonCommercial 3.0 IGO (CC BY-NC 3.0 IGO) — <https://creativecommons.org/licenses/by-nc/3.0/igo/>
- NonCommercial restriction applies to Tycho-2-derived data. Combined expanded datasets and packages containing them are NOT CC BY-SA-only: HYG-derived rows remain CC BY-SA 4.0 and Tycho-2-derived rows and combined datasets remain subject to CC BY-NC 3.0 IGO including the NonCommercial restriction. Distribution must retain both licenses/notices.
- Verbatim source/upstream notices preserved in this repository: `assets/data/hyg_v42_tycho2_NOTICE.txt` and `assets/data/Tycho2_ReadMe.txt` (see also `DATA_LICENSE.txt`).
- `assets/catalogs/RealSky.bin` contains no Tycho-2 rows and remains CC BY-SA 4.0 only.

## Godot Starlight

Cinematic Shaders credits Tiffany352's Godot Starlight project for starfield inspiration and PSF implementation.

- Project: <https://github.com/tiffany352/godot-starlight>

## Dear ImGui

TheStars Generator statically links Dear ImGui (`v1.93.1`, pinned commit `1ddd7ee13d12cf2663ca175141e38398fab39711`). Dear ImGui is not part of the public `TheStars::Core` or `TheStars::D3D11` consumer targets.

- Source: <https://github.com/ocornut/imgui>
- License: MIT. The complete MIT license text and copyright notice from the pinned source checkout (`LICENSE.txt`) are reproduced verbatim below so source and binary distributions both carry the required notice.

```text
The MIT License (MIT)

Copyright (c) 2014-2026 Omar Cornut

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## nlohmann/json

TheStars Infrastructure (`TheStarsInfrastructure`, linked into `TheStarsGenerator`, `TheStarsGenerate`, and `TheStarsBenchmark` executables) uses nlohmann/json privately for JSON documents. It is not exposed in the public `TheStars::Core` or `TheStars::D3D11` link interfaces.

- Version: `v3.12.0` (pinned commit `55f93686c01528224f448c19128836e7df245f72`)
- Source: <https://github.com/nlohmann/json>
- License: MIT. The complete MIT license text and copyright notice from the pinned source checkout (`LICENSE.MIT`) are reproduced below (header text `MIT License` without trailing whitespace) so source and binary distributions both carry the required notice.

```text
MIT License

Copyright (c) 2013-2025 Niels Lohmann

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Segoe UI

TheStars Generator uses the Segoe UI font supplied by supported Windows installations. The font is not redistributed.
