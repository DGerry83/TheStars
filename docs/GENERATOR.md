# TheStars Generator User Guide

`TheStarsGenerator` is the standalone DirectX 11 / Win32 / Dear ImGui reference application built on TheStars' public `D3D11Renderer` API. It previews real-sky and procedural starfields, authors deterministic procedural recipes on a background worker, edits catalog render/rotation metadata with protection controls, saves/loads `STRC` catalogs and JSON generation recipes, exports six-face PNG cubemap sets with optional recipe JSON, and displays live frame/GPU timing statistics.

- Code license: MIT ([LICENSE](../LICENSE)). Data licenses: HYG CC BY-SA 4.0 for `RealSky.bin` and CC BY-SA 4.0 + CC BY-NC 3.0 IGO NonCommercial for expanded HYG + Tycho-2 files — see [CATALOGS.md](CATALOGS.md) and [DATA_LICENSE.txt](../DATA_LICENSE.txt).
- Related guides: [INTEGRATION.md](INTEGRATION.md), [CATALOGS.md](CATALOGS.md), [PERFORMANCE.md](PERFORMANCE.md), [VALIDATION.md](VALIDATION.md).

## 1. Launch, CLI Modes, and Exit Codes

### 1.1 Executable locations

- Source build tree (after `cmake --preset windows-msvc` and building `windows-msvc-debug` or `windows-msvc-release`): `<build>/Debug/TheStarsGenerator.exe` or `<build>/Release/TheStarsGenerator.exe` (for the default preset, `build/windows-msvc/Debug/TheStarsGenerator.exe` and `build/windows-msvc/Release/TheStarsGenerator.exe`).
- Installed package (`cmake --install`) or extracted binary release ZIP (`TheStarsGenerator-0.1.0-win-x64.zip`): `<install-prefix>/bin/TheStarsGenerator.exe` or `<package-root>/bin/TheStarsGenerator.exe` (where `<package-root>` is the extracted `TheStarsGenerator-0.1.0-win-x64/` wrapper folder).

### 1.2 Command-line syntax (`src/main.cpp`)

```text
TheStarsGenerator
TheStarsGenerator --version
TheStarsGenerator --smoke
```

| Invocation | Behavior | Exit code | Stdout / stderr |
|---|---|---|---|
| No arguments (`argc == 1`) | Opens interactive DPI-aware Win32/D3D11/ImGui window | `0` on clean exit (including clean-exit settings/session persistence success); `1` on startup failure or clean-exit persistence/teardown failure | No normal stdout; startup/persistence/teardown diagnostics on stderr (`TheStars Generator error (<context>): ...`) |
| `--version` (sole argument) | Does not open window or initialize COM | `0` | Stdout exact `TheStars Generator 0.1.0\n`; stderr empty |
| `--smoke` (sole argument) | Fixed 5-frame real-sky smoke check plus deterministic gate-based worker responsiveness/cancel/supersession/parity self-checks, then clean-exit persistence in isolated app-data root and teardown | `0` only when all smoke gates, persistence, and clean shutdown pass; `1` on any failure | Stdout exact one line below on success; failure diagnostics on stderr and exit `1` before printing summary line |
| Any other arguments (unknown flags, extra arguments) | Prints usage and exits immediately | `2` | Stderr exact `Usage: TheStarsGenerator [--version | --smoke]\n` |

Exact `--smoke` stdout success line (`Composition.cpp:76-77`, constant `kSmokeSuccessLine`):

```text
smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1
```

Tokens in that fixed line report: `frames=5` fixed verification frames, client/min window sizes (`1600x900` client, minimum `1024x640`), resize check, non-background sky check on the bundled `109,400`-star real sky, UI verification, and isolated session/persistence verification (`sessionVerified=1` is emitted only after `savePersistenceOnExit(true)` and clean window teardown succeed — `--smoke` saves its settings/session into its isolated app-data root, never into real `%APPDATA%`).

### 1.3 Smoke isolation and environment variables

Only **three** `THESTARS_*` environment variables are read by the application (`grep` of `THESTARS_` in `src/` finds only these three `ReadEnvWide` calls, all in `src/Composition.cpp`):

| Environment variable | Used in | Meaning |
|---|---|---|
| `THESTARS_SMOKE_APPDATA_DIR` | `--smoke` startup (`Composition.cpp:960`) | When set and non-empty, overrides the smoke app-data root. It is the **base** app-data directory: files go into `<THESTARS_SMOKE_APPDATA_DIR>/TheStars/settings.json` and `.../session.json` (mirroring `%APPDATA%/TheStars/` layout). Always set this (and/or `APPDATA`) to a temporary directory for automated runs — if unset, `--smoke` creates its own temp directory `thestars_c34_smoke_<pid>_<tick>` under `std::filesystem::temp_directory_path()` and removes it on exit via RAII `ScopedTempDirCleanup` (`Composition.cpp:117-137, 956-977`). Interactive mode does **not** read this variable — interactive mode uses `APPDATA` (`ResolveAppDataBase`, §7.1). |
| `THESTARS_PREVIEW_BMP_PATH` | `--smoke` preview block (`Composition.cpp:2041`) | When set and non-empty in `--smoke`, writes a top-down 32-bit BMP capture of the rendered real-sky + UI (`1600 x 900` client pixels, `5,760,054` bytes: `54 + 1600*900*4` bytes) to this exact file path. Tests set it to an isolated temp file. Does not alter stdout summary line. |
| `THESTARS_SMOKE_METRICS_PATH` | `--smoke` metrics write (`Composition.cpp:2703`) | When set and non-empty in `--smoke`, writes a JSON metrics report after persistence/shutdown to this exact path. Includes C34 export/save review metrics and `async*` responsiveness metrics (canonical key list asserted in `tests/CMakeLists.txt` shell smoke script, e.g. `rotationFrameUploadsAdded`, `tempExportUploads`, `exportRestoreUploads`, `requestedMismatchBytes`, `bakedMismatchBytes`, `rendererRestoredBitExact`, `postExportFrameWithoutReupload`, `exportOverwriteConfirmRestored`, `unsavedDialogCallsBeforeConfirm`, `unsavedBytesUnchangedBeforeConfirm`, `asyncBlockedFramesRendered`, `asyncBlockedCatalogPreserved`, `asyncEditDuringRunKeptRunning`, `asyncCancelQuiet`, `asyncLateCancelPreservedCatalog`, `asyncNewestCanonicalParity`, `asyncElapsedMsPositive`, `asyncRealSkyRestoredAfterAsync`, `asyncShutdownJoinedBeforePersist`, etc.). |

Example isolated smoke run in Git Bash from repository root (writes nothing outside the temp root):

```bash
TMP_SMOKE="$(mktemp -d)"
THESTARS_SMOKE_APPDATA_DIR="$TMP_SMOKE/appdata" \
THESTARS_PREVIEW_BMP_PATH="$TMP_SMOKE/preview.bmp" \
THESTARS_SMOKE_METRICS_PATH="$TMP_SMOKE/metrics.json" \
  ./build/windows-msvc/Release/TheStarsGenerator.exe --smoke
rc=$?
rm -rf "$TMP_SMOKE"
echo "rc=$rc"
```

For interactive automated sessions with isolated state (not `--smoke`), set both `APPDATA` and process CWD to temp directories: `APPDATA=/tmp/... TheStarsGenerator` (Windows process `APPDATA` environment value should be a native Windows path like `C:/...` or `C:\...` when launching the `.exe`).

### 1.4 Bundled `RealSky.bin` lookup order and clean extracted/install behavior

`FindBundledRealSkyPath` (`src/Composition.cpp:215-235`) searches three candidates **in order** and picks the first that exists:

1. `<exeDir>/../assets/catalogs/RealSky.bin` — **installed package layout**: `<install-prefix>/bin/TheStarsGenerator.exe` resolves to `<install-prefix>/assets/catalogs/RealSky.bin` (which `cmake/packaging.cmake` installs).
2. `<exeDir>/assets/catalogs/RealSky.bin` — flat layout with `assets/` directly beside the executable (or if candidate 1 absent in build layout where exe is `<build>/Debug/` or `<build>/Release/`, `<exeDir>/assets` is `<build>/Debug/assets` — normally absent).
3. `<compile-time THESTARS_SOURCE_DIR>/assets/catalogs/RealSky.bin` — fallback to the source checkout path recorded at build time (`CMakeLists.txt` defines `THESTARS_SOURCE_DIR` on `TheStarsGenerator`). This lets build-tree binaries find source `assets/` without CMake copying `assets/` into the build tree, and is a **build-machine-only** fallback: on another machine or a relocated clean directory that compile-time path does not exist.

What happens when real sky is missing or session is invalid:
- Startup reads `settings.json` if it exists (invalid settings fall back to default `ApplicationSettings{}` and dismiss error). Then reads `session.json` if it exists via `presenter.RestoreSession` (`Composition.cpp:1149-1153`).
- `RestoreSession` (`GeneratorPresenter.cpp:875-926`) loads `session.json` (schema/algorithm version checks, validation) and, if `session.ActiveCatalogPath` is non-empty, loads that catalog file from disk (`CatalogLoader` -> `CatalogPublisher`, which mints a fresh runtime `CatalogId`). If the catalog path is missing/unloadable/invalid, `RestoreSession` returns `Failure` (`sessionRestored = false`). If `ActiveCatalogPath` is empty (e.g. an unsaved procedural draft was active at exit), `RestoreSession` succeeds with `ActiveCatalog == nullptr` and restores camera/rotation/render/recipe preferences.
- Fallback (`Composition.cpp:1156-1176`): if `!sessionRestored || afterSession.ActiveCatalog == nullptr`, composition dismisses error and calls `presenter.LoadCatalog(realSkyPath)` to load bundled real sky. When `!sessionRestored` it also resets `presenter` rotation to the fallback real sky's metadata rotation (`(290, 0, 23.33)`). When `sessionRestored` was true but `ActiveCatalog` was null (saved with empty `ActiveCatalogPath`), it loads `RealSky.bin` **while keeping the session's saved `Rotation`** (note the code only calls `SetRotation(metadata.Rotation)` when `!sessionRestored`).
- If that fallback real-sky load fails (asset missing in all candidates or unreadable): writes `TheStars Generator error (bundledRealSky): <message> ...` via `PrintError` AND `The bundled real-sky catalog is missing. Restore assets/catalogs/RealSky.bin or create a procedural catalog. path=<realSkyPath>` (`UiText("error.realSkyMissing")` plus ` path=`) to stderr and exits with status `1` (`Composition.cpp:1163-1168`).

Clean extracted package guidance (final release package `TheStarsGenerator-0.1.0-win-x64.zip`):
- Release `cmake --install` and the extracted binary ZIP share the same install-tree layout: `<prefix>/bin/` (`TheStarsGenerator.exe`, `TheStarsGenerate.exe`, `TheStarsBenchmark.exe`), `<prefix>/assets/` (full assets tree including expanded NonCommercial data and `.csv.gz` — see data license warning in §12), `<prefix>/include/` (21 public headers), `<prefix>/lib/` (static libs and `lib/cmake/TheStars` config), `<prefix>/docs/` (the five guides and `docs/images/*.png`), `<prefix>/examples/MinimalD3D11/` (`README.md`, `CMakeLists.txt`, `main.cpp`), `<prefix>/tools/` (Python catalog CLIs/modules and `README.md` — excludes `build_release_package.py`, caches, and native `benchmark/` sources), and root `README.md` (package-specific `cmake/PackageREADME.md`), `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, `CHANGELOG.md`. In the binary ZIP these all sit inside the single wrapper folder `TheStarsGenerator-0.1.0-win-x64/`.
- Keep `<install-prefix>/assets/catalogs/RealSky.bin` in place relative to `<install-prefix>/bin/` so candidate 1 resolves. The generator does not require network access, game installation, KSP, Unity, RenderDoc, or Python to run interactively.
- Root `README.md` in the install tree and binary ZIP is installed from `cmake/PackageREADME.md` rather than source `README.md`, so its relative links resolve to installed files inside the clean extracted directory (audited mechanically in C41 — see [VALIDATION.md](VALIDATION.md)). Note that `TheStarsGenerate` has no `--version` or `--smoke` flag: its documented CLI is `TheStarsGenerate <recipe.json> <output.bin> [--overwrite]` (usage errors exit `2`; see [CATALOGS.md](CATALOGS.md#4-native-procedural-generator-cli-thestarsgenerate)).
- Generator never writes settings/session/catalogs to current working directory: state files are written under `<appDataBase>/TheStars/` and native file dialogs use `OFN_NOCHANGEDIR` so browsing folders in a dialog does not change process CWD (`Win32FileDialog.cpp:164, 207`).

## 2. Window Layout, Typography, and Navigation

- **Default window**: client `1600 x 900` pixels, minimum client `1024 x 640` pixels. On interactive startup with a valid saved session, client size is restored clamped to width `1024..16384` and height `640..16384` (`Composition.cpp:1212-1222`); on clean exit saved client width/height are clamped to `1024..16384` and `640..16384` and panel width to `320..520` (`Composition.cpp:1751-1756`).
- **Layout bars** (`UiTokens` values tested in `UiContractTests`):
  - Top menu bar: `28 px` height (`MenuBarHeightPx` scaled by UI/DPI scale) — always present, even when F1 hides the rest of the UI.
  - Settings panel: opaque right-side panel (`UiPalette::Panel` = `#161A1F`), default width `380 px` (`SettingsPanelDefaultWidthPx`), resizable between `320 px` and `520 px` by **dragging the 8 px wide left-edge splitter strip** (`##panelWidthSplitter` invisible button at `ImGuiGeneratorView.cpp:1471-1484` — drag horizontally with left mouse button; width clamped `[320, 520]` and synced to `Window.SettingsPanelWidth`).
  - Status bar: `24 px` height (`StatusBarHeightPx`) along bottom — displays status text (formatted from matching notification text when available, else `StatusStringId` table text with placeholder substitution via `FormatStatusText`, `ImGuiGeneratorView.cpp:129-171`). F1 hides **both** settings panel and status bar (`view.showUi` / `UiVisible` false), leaving top menu bar and full starfield viewport. F1 again restores them.
  - Viewport: fills the remaining client area to the left of the settings panel (full client width when panel hidden by F1). Starfield always renders the active catalog — **there is no starfield enable/disable toggle** (AC25, verified by `UiContractTests` string token audit).
- **UI scale and fonts**: Segoe UI base font size `16 px` (`UiFontSizePx`), control height token `28 px`, base spacing `8 px`, rounding `4 px`, border `1 px`. `UI Scale` menu offers `100%`, `125%`, `150%`, `200%` (`SupportedUiScalePercent`, default `100%`), multiplied by window DPI scale; Segoe UI font is provided by Windows and never redistributed (`THIRD_PARTY_NOTICES.md`).
- **Toast overlay**: the latest non-error notification with non-empty text renders for `5000 ms` (`SuccessToastDurationMs`) in a small borderless `NoInputs` panel near the **bottom-left of the viewport** (`ImGuiGeneratorView.cpp:558-616`), colored green (`UiPalette::Success`) for success, amber (`#FFB454`) for warning, and primary text (`#E6EAF0`) for info. Toasts never intercept mouse clicks (`ImGuiWindowFlags_NoInputs`).
- **Accent / colors**: accent `#9ACD32` (`UiPalette::Accent`), viewport background `#000000`, border `#303944`, widget `#252B33`, hover `#35404C`, active `#4A6472`, warning `#FFB454`, error `#FF6B6B`.

## 3. Mouse, Keyboard, and Input Capture Rules

Input is routed by `Win32InputRouter` (`src/Infrastructure/Generator/Win32InputRouter.cpp`) with viewport bounds restricted to the sky viewport (excluding panel/menu/status areas).

| Input | Action | Exact conditions / notes |
|---|---|---|
| Right mouse button drag over viewport | Look (`YawDegrees` / `PitchDegrees`) | Sensitivity `0.125°` per pixel (`kLookDegreesPerPixel`). Pressing RMB inside viewport bounds captures mouse on window (`RmbCaptured_`); movement applies look and consumes input. Suppressed when ImGui wants mouse capture (`WantCaptureMouse`) or click starts outside viewport. |
| Mouse wheel over viewport | Multiplicative vertical FOV zoom | Wheel delta normalized by `120` (`kWheelNotchDelta`) into `notches`; inward positive notches multiply FOV by `0.95^notches` (`fov * pow(0.95, n)`), outward negative notches divide by `0.95^|n|` (`Win32InputRouter.cpp:382-386`); clamped to `[1.0°, 100.0°]` (`kMinVerticalFovDegrees = 1.0F`, `kMaxVerticalFovDegrees = 100.0F`, `kWheelFovScalePerNotch = 0.95F` in `Win32InputRouter.h:19-21`). Example: `60°` one inward notch -> `57.0°`. |
| `Esc` (`VK_ESCAPE`, non-repeat) | Release right-mouse drag capture / OS capture | Checked before keyboard-capture block (`Win32InputRouter.cpp:231-248`): releases owned RMB capture or window capture and consumes event if something was released; otherwise not consumed. Does **not** exit the generator. |
| `Home` (`VK_HOME`, non-repeat) | Reset camera orientation and FOV | `ResetCamera()` sets `CameraState_ = ViewportCameraState{}` -> yaw `0`, pitch `0`, vertical FOV `60°` (`Win32InputRouter.cpp:75, 264-268`). Does **not** change catalog `Rotation` metadata. Blocked when ImGui `WantCaptureKeyboard` or `WantTextInput` is true (`:261-263`). |
| `F1` (`VK_F1`, non-repeat) | Toggle settings panel + status bar visibility | Toggles `inputRouter.UiVisible_` and synced view `UiVisible` — processed **before** the keyboard-capture block (`:254-258`) so F1 works even while a text field is focused. |
| `Ctrl+O` (`Ctrl` down + `'O'`/`'o'`, non-repeat) | Load Catalog dialog | Sets load-catalog pending action (`kActionLoadCatalog`); suppressed when `WantCaptureKeyboard` or `WantTextInput` is true (so typing `o`/`s` into text fields never triggers file dialogs). |
| `Ctrl+S` (`Ctrl` down + `'S'`/`'s'`, non-repeat) | Save active catalog (with overwrite confirmation when existing path) | Sets save-catalog pending action; suppressed by keyboard capture/text input as above. In composition action handler Save is also skipped when `current.ReadOnly` is true (`Composition.cpp:1476-1493`). |

On window focus loss (`WM_KILLFOCUS` or `WM_ACTIVATEAPP` with `wParam == FALSE`), router calls `ClearInteractionState()` clearing `CtrlDown_` and RMB drag state so keys/buttons cannot stick after alt-tab. Viewport bounds are recomputed from current layout each frame and synced into router (`ToRouterBounds`).

## 4. Menus (Exact Labels, Enable Rules, and Actions)

Labels below are the exact `UiStrings` English strings; string IDs are noted in parentheses for cross-reference with the Section 7 inventory in [VALIDATION.md](VALIDATION.md).

### 4.1 File menu (`menu.file` = `File`)

| Item label (string ID) | Shortcut shown | Enabled when (`ImGuiGeneratorView.cpp:429-466`) | Action |
|---|---|---|---|
| `Load Catalog...` (`file.loadCatalog`) | `Ctrl+O` | Always enabled | Opens native Open Catalog dialog (`OpenFile("Open Catalog", "TheStars Catalog (*.bin)\|*.bin")`). Cancel is quiet — no error dialog or status change (`LoadCatalogFromDialog` returns `Cancelled` without `RecordFailure`, `GeneratorPresenter.cpp:162-178`). On load success: publishes new active catalog, sets status `status.catalogLoaded` (`Loaded {name} ({count} stars).`), then composition sets rotation to loaded catalog's `Metadata().Rotation` (`Composition.cpp:1464-1470`). |
| `Save Catalog` (`file.saveCatalog`) | `Ctrl+S` | `!state.ReadOnly && ActiveCatalog != nullptr` (disabled for read-only or no active catalog) | Saves active catalog in place (or opens Save As if `ActiveCatalogPath` is empty). Existing target path triggers `Overwrite existing files?` confirmation modal first (`PendingOverwriteKind::ActiveCatalog`). Skipped by handler if `current.ReadOnly` (`Composition.cpp:1476-1493`). |
| `Save Catalog As...` (`file.saveCatalogAs`) | — | `ActiveCatalog != nullptr` (enabled even for read-only catalogs) | Opens Save File dialog titled `Save Catalog As` (`UiText("catalog.saveAsTitle")`), filter `TheStars Catalog (*.bin)\|*.bin`, suggested filename `<ActiveDisplayName>.bin` (or `<catalog.defaultFileName>.bin` = `MyStarfield.bin` when display name empty — `Composition.cpp:1394-1399`). If target exists -> overwrite confirmation modal; then `SaveCatalogAs` (`Composition.cpp:1376-1390`, `1355-1375`). |
| `Load Generation Recipe...` (`file.loadRecipe`) | — | `!state.ReadOnly` (`DisabledGuard recipeGate(state.ReadOnly)`) | Opens JSON recipe dialog (`Load Generation Recipe`, filter `JSON recipe (*.json)\|*.json`). Cancel is quiet (`LoadRecipeFromDialog` returns `Cancelled` without recording failure). On success replaces editable recipe draft `Recipe_` and sets Generation to `Running` if a generation job is active, else `Pending` if draft differs from base recipe (`status.generationPending`) or `Idle` if equal; resets `LastError` (`GeneratorPresenter.cpp:638-671`). Does **not** auto-run generation — click Generate Catalog. |
| `Save Generation Recipe` (`file.saveRecipe`) | — | Always enabled in menu (`ImGuiGeneratorView.cpp:455-459` has no `DisabledGuard`) | Saves File dialog titled `Save Generation Recipe` (`UiText("file.saveRecipe")`), filter `JSON recipe (*.json)\|*.json`, suggested name `recipe.json` (`Composition.cpp:1535-1556`). Existing target -> overwrite confirmation (`PendingOverwriteKind::RecipePath`). Saves the **current draft `Recipe_`** (not the last submitted recipe) via `presenter.SaveRecipe` after `JsonRecipeRepository` validation; failure records `error.recipeSave` error and notification; Cancel is quiet on Cancel (`ErrorCode::Cancelled` -> `pendingOverwrite` untouched, no `RecordFailure` for Cancel — `Composition.cpp:1553-1556` only reports non-Cancel errors). |
| `Exit` (`file.exit`) | — | Always enabled | Sets `exitRequested = true` (`Composition.cpp:1637-1640`), breaking the interactive loop into clean-exit shutdown and persistence (§7.3) — same exit path as closing window X (`WM_CLOSE` sets close/exit path). |

### 4.2 View menu (`menu.view` = `View`)

| Item label | Shortcut / state | Action |
|---|---|---|
| `Show UI` (`view.showUi`) | `F1`, checked when `state.UiVisible` is true | Toggles `kViewActionToggleUiVisible` -> presenter/view UI visibility (settings panel and status bar show/hide; menu bar remains). |
| `Reset View` (`view.resetView`) | `Home` | Sets `kViewActionResetCameraView` -> resets `inputRouter.ResetCamera()` (`ViewportCameraState{}`: yaw `0°`, pitch `0°`, FOV `60°`) and syncs presenter camera (`Composition.cpp:1627-1632`). |
| `Vsync` (`settings.vsync`) | Checkbox `state.Settings.Vsync` (default `true`) | Toggles `ApplicationSettings.Vsync` (`!vsync`) via `actions.ApplicationSettings`; applied by presenter `SetApplicationSettings` validation and used by swapchain present sync on subsequent presents. Persisted in `settings.json` under `"application.vsync"`. |
| `UI Scale` (`settings.uiScale`) | Submenu with radio items `100%`, `125%`, `150%`, `200%` (formatted `"%u%%"`) | Sets `ApplicationSettings.UiScale` to selected percent; validated by `ApplicationSettingsValidator` (enum `{100,125,150,200}`) and applied immediately via `applyUiScale` re-applying style (`Composition.cpp:1436-1445`); persisted in `settings.json` under `"application.uiScale"`. |

### 4.3 Export menu (`menu.export` = `Export`)

- `Export Cubemap Faces...` (`export.open`) — always enabled menu item: calls `SelectTab(GeneratorViewTab::Export)` to switch the settings panel's selected tab to **Export**. It selects the tab inside the panel; if F1 hid the settings panel (`UiVisible == false`), press F1 to show the panel and see it.

### 4.4 Help menu (`menu.help` = `Help`) and About dialog

Actual current behavior (`ImGuiGeneratorView.cpp:516-525, 699-732` — documented per ruling `C40-D4`, do not expect a separate documentation browser):

- **`Documentation` (`help.documentation`)** and **`About TheStars` (`help.about`)** menu items **both** set `ShowAbout_ = true` and open the same **About TheStars** dialog. Neither opens an external docs viewer or web page in current runtime (differs from old design Notes column text `"Opens docs"` — see `VALIDATION.md` string notes).
- **About dialog contents**:
  - Title `About TheStars` (`about.title`); window has close button (`&ShowAbout_` visible), centered at viewport center, no move/resize/collapse, auto-size.
  - Version line: `Version {version}` (`about.version`) with `{version}` replaced by `TheStars::Version` -> displays `Version 0.1.0`.
  - Static label text `Project repository` (`about.projectLink`) followed by colored text `https://github.com/DGerry83/TheStars` drawn with `ImGui::TextColored` (`ImGuiGeneratorView.cpp:709-711`) — **rendered as static colored text, not a clickable hyperlink** (you can read/copy the URL yourself; no ShellExecute is called).
  - Button `View licenses and attribution` (`about.licenses`): toggles an inline license bullet list inside the dialog (`TheStars code: MIT License`, `Cinematic Shaders adaptations: MIT License (DGerry83)`, `HYG Database / Astronexus / ESA Hipparcos: CC BY-SA 4.0 (Astronexus)`, `Tycho-2 Catalogue: CC BY-NC 3.0 IGO (noncommercial)`, `Dear ImGui v1.93.1: MIT License (Omar Cornut)`, `nlohmann/json v3.12.0: MIT License (Niels Lohmann)`, `Godot Starlight inspiration: Tiffany352`). Click again to collapse. Full license texts are in `LICENSE`, `DATA_LICENSE.txt`, and `THIRD_PARTY_NOTICES.md`.
  - Button `Cancel` (`common.cancel`): closes the dialog (`ShowAbout_ = false`). Window close `X` also closes it.

### 4.5 Error modal dialog

When `state.LastError` or view `ViewError_` has an error and overwrite confirmation is not open (`ImGuiGeneratorView.cpp:735-765`):
- Centered borderless/no-title modal displaying the error `Message` wrapped in error-red text (`#FF6B6B`), and on a following line the `Field` in muted color if `Field` is present.
- A single button labeled `Cancel` (`common.cancel` text): clicking it clears `ViewError_` and emits `kViewActionDismissError` -> `presenter.DismissError()` (`Composition.cpp:1616-1618`). It only dismisses the message — it does **not** retry the failed operation (there is no `Retry` or `Recreate Renderer` button in the error dialog; those string IDs are reserved in the string inventory).

## 5. Starfield Tab — All Sections and Controls

Sections are drawn in this exact order (`DrawStarfieldTab`, `ImGuiGeneratorView.cpp:832-1210`), with exact string-table heading texts:

1. `Star Catalog` (`section.catalog`)
2. `RENDERING` (`section.rendering`)
3. `CATALOG ROTATION` (`section.catalogRotation`)
4. `MAIN GENERATION` (`section.mainGeneration`)
5. `ADVANCED GENERATION` (`section.advancedGeneration`) — followed inside its block by subheading `GALACTIC STRUCTURE` (`section.galacticStructure`)

![Generator Starfield tab with bundled real sky](images/starfield-view.png)

### 5.1 Star Catalog section (`section.catalog` = `Star Catalog`)

- **Header lines**: label `Active Catalog` (`catalog.active`) and active catalog name below it (or `(None)` `catalog.none` when no active catalog); two label/value rows:
  - `Display Name` (`catalog.displayName`) -> `state.ActiveDisplayName` (or `(None)` if empty).
  - `Filename` (`catalog.fileName`) -> filename portion of `ActiveCatalogPath`, or `MyStarfield.bin` (`TextOf("catalog.defaultFileName")` = `"MyStarfield"` + `".bin"`) when path is empty (`ImGuiGeneratorView.cpp:843-854`).
- **Buttons row 1**:
  - `Save` (`catalog.save`): disabled when `state.ReadOnly || ActiveCatalog == nullptr` -> emits Save Catalog action (same as Ctrl+S).
  - `New` (`catalog.new`): always enabled -> starts a **New Procedural Sky draft** (exact workflow in §6.1 below).
  - `Save As...` (`catalog.saveAs`): disabled when `ActiveCatalog == nullptr` -> emits Save As dialog flow.
- **Read-only and protection controls**:
  - `Read-Only Protection` checkbox (`catalog.readOnly`): drawn **only when** `ActiveCatalog->Metadata().ReadOnly` is true (`ImGuiGeneratorView.cpp:928-939`). Checkbox value shown is `state.ReadOnly` (effective read-only = metadata `ReadOnly` AND not temporarily unlocked). Clicking to **check** (while temporarily unlocked) emits `kViewActionProtectCatalog` -> `presenter.ProtectActiveCatalog()` which immediately clears temporary unlock (`ProtectionUnlocked_ = false`) without saving to disk. Clicking to **uncheck** opens the **Unlock confirmation modal** (does not unlock directly on click).
  - `Unlock for Editing` button (`catalog.unlock`): shown whenever `state.ReadOnly` is true -> also opens the **Unlock confirmation modal**.
  - **Unlock confirmation modal** (`ImGuiGeneratorView.cpp:622-647`): text `confirm.unlock` = `Unlock {name} for editing? Changes affect the saved catalog only when you save.` with `{name}` replaced by active display name; two side-by-side buttons:
    - `Unlock for Editing` (`catalog.unlock`) -> sets `kViewActionUnlockConfirmed` -> `presenter.UnlockActiveCatalog()` (`ProtectionUnlocked_ = true`) and closes modal. This unlock is **in-memory only** (`ProtectionUnlocked_` temporary session state, `EffectiveReadOnly()` becomes false so generation settings can be edited and `Save` enabled).
    - `Cancel` (`common.cancel`) -> closes modal with no change.
  - After temporary unlock, `EffectiveReadOnly()` is false until you save (which persists `ReadOnly = false` and clears temporary unlock), re-check `Read-Only Protection`, load another catalog, or load/restore session (`ProtectionUnlocked_` reset to false on load/session restore).
- `Delete Catalog` button (`catalog.delete`): disabled when `ActiveCatalog == nullptr || state.ReadOnly || ActiveCatalogPath.empty() || ActiveCatalogPath == BundledCatalogPath_` (`ImGuiGeneratorView.cpp:948-949` — unsaved drafts, read-only catalogs, and the bundled real-sky path are disabled). Clicking opens **Delete confirmation modal** (`confirm.delete` = `Delete {name}? This permanently deletes the catalog file.` with `{name}` replaced by display name) with buttons `Delete Catalog` (`catalog.delete` -> `kViewActionDeleteConfirmed`) and `Cancel` (`common.cancel` -> close modal). Composition re-checks protection/bundled/unset path before deleting (`Composition.cpp:1504-1521`): protected/unsaved/bundled paths set external error `"Refused to delete a protected or bundled catalog file."` with field `"catalogDelete"` and `ErrorCode::InvalidInput`. Confirmed deletion deletes the file from disk (`DeleteFile` via `WindowsFileSystem`) and sets `ActiveCatalog_ = nullptr`, path cleared, status `status.noCatalog` (`No catalog loaded`) — the starfield then draws zero stars until a catalog is loaded or generated.
- **`Open Folder` button** (`catalog.openFolder`): label is `Open Folder` (`catalog.openFolder` string ID) — in the **Star Catalog** section it does **not** open Windows Explorer. It opens the folder-selection dialog (`ChooseFolder(UiText("catalog.openFolder"))` titled `Open Folder`) to **choose the catalog browse folder** (`Composition.cpp:1582-1593`), then refreshes the catalog list from that folder via `presenter.RefreshCatalogList(chosen)`. When `CatalogBrowseFolder` is non-empty its path is shown in muted text below the button. Cancel in folder dialog is quiet (no error modal; only non-Cancel errors are reported).
- **Catalog list box** (`ImGuiGeneratorView.cpp:956-996`):
  - Bordered child box of height `150 * effectiveScale` px.
  - Initial browse folder at startup is the directory of the resolved bundled `RealSky.bin` (`presenter.RefreshCatalogList(realSkyPath.parent_path())` at `Composition.cpp:1223`).
  - Entries come from `StrcCatalogRepository::Enumerate` (`src/Infrastructure/Catalog/StrcCatalogRepository.cpp:88-115`): enumerates `.bin` files in that folder, runs full `Load` on each, **silently skips any `.bin` file that fails to load/validate** (corrupt/wrong format `.bin` files simply do not appear), and sorts by native path lexicographically.
  - Each selectable row displays `entry.Metadata.DisplayName` prefixed by `"[RO] "` (`catalog.readOnlyPrefix` string ID) when `entry.Metadata.ReadOnly` is true (`[RO] Name` prefix includes trailing space).
  - **Single click** selects row (`SelectedCatalogIndex_`), **left double-click** loads that entry's path directly (`ImGuiSelectableFlags_AllowDoubleClick` -> `actions.LoadCatalogPath`). A row matching `ActiveCatalogPath` (or selected index) shows selected highlight.
  - `Load` button below list (`catalog.load`): disabled unless `SelectedCatalogIndex_` is a valid in-range index (`ImGuiGeneratorView.cpp:976-990`). Clicking loads the selected entry's path (`actions.LoadCatalogPath` -> `presenter.LoadCatalog` then `presenter.SetRotation(Metadata().Rotation)`). (String ID `catalog.cancel` `"Cancel"` is not used for a list button — reserved in string inventory.)

### 5.2 Rendering section (`section.rendering` = `RENDERING`)

Render settings are **view/preview settings** (not generation settings): they are **editable even when the catalog is read-only** (`SetRenderSettings` in `GeneratorPresenter.cpp:371-375` has no read-only guard) and are stored in `session.json` (`session.Render`), **not** written into STRC `.bin` catalogs on Save (STRC stores catalog metadata/rotation/stars, not `RenderSettings`).

Controls in exact draw order (`ImGuiGeneratorView.cpp:1004-1088`; ranges from `SettingDescriptor` `UiMinimum`/`UiMaximum`):

| Label (string ID used for label) | Widget and options / range | Bound `RenderSettings` field | Notes |
|---|---|---|---|
| `Star Size Mode` (`render.starSizeMode`) | Combo: `Angular (arcminutes)` or `Legacy (pixels)` | `SizeMode` (`StarSizeMode::Angular=0` or `Legacy=1`) | Fresh default `Legacy` (`0.5 px` sigma) |
| `Star Softness` (`render.starSoftness`) — when Angular | Slider `1.0` to `2.0` (arcminutes UI range) | `AngularSigma` | Shown **only** in Angular mode; tooltip `render.starSoftnessTip` (`Gaussian angular sigma in arcminutes, or legacy sigma in pixels.` — shared tooltip text) |
| `Star Softness` (`render.starSoftness`) — when Legacy | Slider `0.5` to `4.0` (pixels) | `LegacyPixelSigma` | Shown **only** in Legacy mode; fresh default `0.5` px |
| `Exposure` (`render.exposure`) | Slider `-2.0` to `8.0` EV | `Exposure` | Applied as `2^Exposure` multiplier on star color flux |
| `Bloom Threshold` (`render.bloomThreshold`) | Slider `0.0` to `10.0` display units | `BloomThreshold` (linear) | Display = linear × `100` (`BloomThresholdToUi`); linear range `0.0–0.1`; default linear `0.08` displays as `8.0` |
| `Bloom Intensity` (`render.bloomIntensity`) | Slider `0.0` to `2.0` display units | `BloomIntensity` (linear) | Display = `sqrt(2 * linear)` (`BloomIntensityToUi`); converted back `display^2 * 0.5` clamped `[0,2]` linear; linear default `0.5` displays as `1.0` |
| `Bloom Mode` (`render.bloomMode`) | Combo: `Classic (Spiky)` / `Soft HDR` | `Bloom` (`BloomMode::Classic` / `SoftHdr`) | Default `Soft HDR`; both supported with Off/ACES and Linear/sRGB |
| `Tonemapping` (`render.toneMapping`) | Combo: `Off` / `ACES` | `Tonemapping` (`ToneMapping::Off`/`ACES`) | Note label is `Tonemapping` (string text) and field is `Tonemapping` |
| `Output Transform` (`render.outputTransform`) | Combo: `Linear` / `sRGB` | `Output` (`OutputTransform::Linear`/`Srgb`) | Default `sRGB` |
| `Atmospheric Extinction Preview` (`render.extinction`) | Slider `0.0` to `2.0` | `ExtinctionPreview` | Manual multiplier `1/(1+strength)` at `strength > 0`, else `1.0` (`0` = Off); tooltip `render.extinctionTip`: `Manual preview multiplier; no atmosphere is simulated. Off disables the effect.` No atmosphere is simulated |
| `Glare / Planetary Dimming Preview` (`render.dimming`) | Slider `0.0` to `2.0` | `DimmingPreview` | Same multiplier formula `1/(1+strength)`; tooltip `render.dimmingTip` says no sun or planet is simulated; `0` = Off |

- If `RenderSettingsValidator` finds draft invalid (`!state.RenderSettingsValid`), red text `Invalid settings: {details}` (`error.invalidSettings`) is shown below these sliders with `{details}` replaced by `LastError->Message` if present else `"render"` (`ImGuiGeneratorView.cpp:1090-1095`). `CanExport` also requires `RenderSettingsValid`.
- PSF kernel clarification: `LegacyPixelSigma` and `AngularSigma` are Gaussian PSF kernel widths for point-source stars, **not** physical stellar disk sizes (see [INTEGRATION.md](INTEGRATION.md) §6.2 for exact formula and shader pixel clamp `[0.5, 100]` px).

### 5.3 Catalog Rotation section (`section.catalogRotation` = `CATALOG ROTATION`)

Three sliders in order (`ImGuiGeneratorView.cpp:1099-1118`):
- `Rotation X (Tilt)` (`render.rotationX`) -> `EulerDegrees.X` (`0.0` to `360.0` degrees)
- `Rotation Y (Yaw)` (`render.rotationY`) -> `EulerDegrees.Y` (`0.0` to `360.0` degrees)
- `Rotation Z (Roll)` (`render.rotationZ`) -> `EulerDegrees.Z` (`0.0` to `360.0` degrees)
- All three sliders share tooltip `render.rotationTip` = `Align catalog directions with the renderer's coordinate system.`. Values are clamped to `[0.0, 360.0]` degrees.

Behavior:
- Rotation changes call `presenter.SetRotation(rotation)` -> updates `Rotation_` and `RotationDirty_ = (ActiveCatalog != nullptr && rotation != Metadata().Rotation)` (`GeneratorPresenter.cpp:405-410`). Dirty state for saving/view is `IsDirty_ || RotationDirty_` (`GeneratorStateView.cpp:32`).
- Interactive viewport preview uses zero catalog re-upload camera compensation (`BuildCompensatedCamera`) as explained in [INTEGRATION.md](INTEGRATION.md) §5.2. Rotation sliders do **not** clear or change `Recipe_` generation settings and do **not** cancel running generation.
- Rotation values are persisted into `session.json` (`session.Rotation`, validated `[0, 360]` degrees by `SessionStateValidator`) on clean exit and into the **catalog's `Metadata().Rotation`** when you Save or Save As (see §6.4).

### 5.4 Main Generation, Advanced Generation, and Galactic Structure (`generation.*`)

Generation widgets are grouped inside `DisabledGuard(state.ReadOnly)` (`ImGuiGeneratorView.cpp:1137, 1197, 1205`):
- When effective read-only is true, generation sliders and `Randomize Seed` are disabled (grayed out and non-interactive). `Generate Catalog` and `Cancel` buttons are outside those disabled groups, with their own enable rules below.
- Programmatic `SetGenerationSettings` when read-only fails with `InvalidInput` message `"Catalog is read-only; unlock before editing generation settings."` field `"readOnly"`.

Slider labels use Section 7 label string IDs (some label IDs differ from descriptor IDs — e.g. `generation.count` descriptor uses label string ID `generation.size` = `Catalog Size`):

| Section | Label text (label string ID) | Field (`GenerationSettings` / recipe `"generation.*"` key) | UI slider range | API canonical range | Fresh default |
|---|---|---|---|---|---|
| Main | `Catalog Seed` (`generation.seed`) | `Seed` (`generation.seed`) | `0` to `99999` (integer slider) | `0` to `2147483647` | `12345` |
| Main (inline right of Seed) | `Randomize Seed` (`generation.randomizeSeed` button) | `Seed` | — | — | Deterministic LCG button: next seed = `(max(0, currentSeed) * 1664525 + 1013904223) % 100000` (`ImGuiGeneratorView.cpp:1145`) — not cryptographic random, cycles deterministically through `[0, 99999]` |
| Main | `Catalog Size` (`generation.size`) | `Count` (`generation.count`) | `1000` to `100000` (integer slider) | `1` to `500000` | `50000` |
| Main | `Hero Star Count` (`generation.heroCount`) | `HeroCount` (`generation.heroCount`) | `16` to `1024` (integer slider) | `16` to `1024` (plus cross-field `<= Count/4`) | `128` |
| Main | `Min Magnitude` (`generation.minMagnitude`) | `MinMagnitude` | `-2.0` to `3.0` | same | `-1.0` |
| Main | `Max Magnitude` (`generation.maxMagnitude`) | `MaxMagnitude` | `5.0` to `12.0` | same | `10.0` |
| Main | `Main Sequence Strength` (`generation.mainSequence` label ID) | `MainSequenceStrength` (`generation.mainSequenceStrength` key) | `0.0` to `1.0` | same | `0.8` |
| Main | `Red Giant Frequency` (`generation.redGiant` label ID) | `RedGiantFrequency` (`generation.redGiantFrequency` key) | `0.0` to `1.0` | same | `0.05` |
| Main | `Color Saturation` (`generation.colorSaturation`) | `ColorSaturation` | `0.5` to `4.0` | same | `1.0` |
| Advanced | `Brightness Distribution` (`generation.magnitudeBias`) | `MagnitudeBias` | `0.02` to `0.5` | same | `0.25` |
| Advanced | `Stellar Population` (`generation.populationBias`) | `PopulationBias` | `-1.0` to `1.0` | same | `0.0` |
| Advanced | `Star Clustering` (`generation.clustering`) | `Clustering` | `0.0` to `1.0` | same | `0.6` |
| Galactic Structure | `Disc Flatness` (`generation.discFlatness`) | `DiscFlatness` | `0.0` to `1.0` | same | `0.85` |
| Galactic Structure | `Disc Falloff` (`generation.discFalloff`) | `DiscFalloff` | `0.5` to `10.0` | same | `3.0` |
| Galactic Structure | `Band Boost` (`generation.bandBoost`) | `BandBoost` | `0.0` to `10.0` | same | `0.0` |
| Galactic Structure | `Band Sharpness` (`generation.bandSharpness`) | `BandSharpness` | `1.0` to `50.0` | same | `20` |
| Galactic Structure | `Bulge Intensity` (`generation.bulgeIntensity`) | `BulgeIntensity` | `0.0` to `20.0` | same | `5.0` |
| Galactic Structure | `Bulge Width` (`generation.bulgeWidth`) | `BulgeWidth` | `0.01` to `1.57` | same | `0.50` |
| Galactic Structure | `Bulge Height` (`generation.bulgeHeight`) | `BulgeHeight` | `0.01` to `1.0` | same | `0.50` |
| Galactic Structure | `Bulge Softness` (`generation.bulgeSoftness`) | `BulgeSoftness` | `0.0` to `1.0` | same | `0.0` |
| Galactic Structure | `Bulge Noise Scale` (`generation.bulgeNoiseScale`) | `BulgeNoiseScale` | `0.0` to `100.0` | same | `20.0` |
| Galactic Structure | `Bulge Noise Strength` (`generation.bulgeNoiseStrength`) | `BulgeNoiseStrength` | `0.0` to `1.0` | same | `0.0` |

Tooltips: magnitude sliders use `generation.magnitudeTip` (`Apparent visual magnitude; lower values are brighter.`); all Galactic Structure sliders share `generation.galacticTip` (`Controls deterministic galactic distribution and shape.`). Float sliders read `descriptor->UiMinimum`/`UiMaximum` from `FindSettingDescriptor` (fallback constants match descriptor UI bounds).

`generation.algorithmVersion` (`1` fixed descriptor) is part of `Recipe` (`Recipe.SchemaVersion = 1`, `Recipe.AlgorithmVersion = 1` and `Recipe.Settings.AlgorithmVersion = 1`), not a visible slider.

Buttons and state text immediately below Main Generation sliders (`ImGuiGeneratorView.cpp:1161-1195`):
- Two side-by-side half-width buttons: left **`Generate Catalog`** (`generation.generate`), right **`Cancel`** (`generation.cancel`).
  - `Generate Catalog` enabled iff `state.CanGenerate` = `!state.ReadOnly && state.RecipeValid` (`GeneratorStateView.cpp:35` — remains **enabled during running work** whenever draft is valid and catalog unlocked).
  - `Cancel` enabled iff `state.CanCancel` = `presenter.ActiveGenerationJobId_ != 0` (nonzero running job ID; disabled when idle/pending).
- Below buttons:
  - `Generating...` (`generation.generating` text) shown when `state.Generation == GenerationState::Running`.
  - `Generation settings changed. Generate to apply them.` (`status.generationPending` text) shown when `state.GenerationPending` (view field = `presenter.Generation_ == GenerationState::Pending` — not shown while `Running` or `Idle`).
  - Red `Invalid settings: {details}` (`error.invalidSettings` text) when `!state.RecipeValid` (`GenerationSettingsValidator` fails on draft — `{details}` = `LastError.Message` if `LastError` set else `"generation"`).

## 6. Workflows: New, Generate, Cancel, Save, Unlock, Load, Delete

### 6.1 Explicit New -> Edit -> Generate workflow (`New` button and `NewProceduralSky`)

Clicking `New` (`catalog.new`) calls `presenter.NewProceduralSky()` (`GeneratorPresenter.cpp:103-123`; action wiring `Composition.cpp:1500-1503` — direct call with no confirmation modal):

1. **Cancels/invalidate outstanding generation** for external change (`InvalidateGenerationForExternalChange()`), so any running worker's late result cannot overwrite the new draft.
2. Resets editable recipe draft to default `GenerationRecipe{}` (`Count = 50,000`, `Seed = 12345`, etc., `SchemaVersion = 1`, `AlgorithmVersion = 1`) and view rotation `Rotation_` to `(0, 0, 0)`.
3. Clears `ActiveCatalogPath_` to empty, resets `ProtectionUnlocked_ = false`, sets `NewProceduralDraft_ = true`, sets `Generation_ = GenerationState::Pending` and `GenerationProgress_ = 0` (also resets export job state to `Idle`).
4. Sets `IsDirty_ = false` and `RotationDirty_ = false`, keeps `CatalogState_` as `Ready` if `ActiveCatalog_ != nullptr` (else `Empty`), clears `LastError_`, sets `StatusStringId_ = "status.generationPending"`, and adds an Info notification with text `Generation settings changed. Generate to apply them.`.
5. **Current sky is preserved on screen**: `ActiveCatalog_` itself is **not** cleared or replaced by `New` — the previously active real sky (or last loaded/generated catalog) continues rendering unchanged until a new `Generate` succeeds. Because `ActiveCatalogPath_` is now empty, if you exit after `New` without a saved file, session `ActiveCatalogPath` is saved as `""`: on next launch `RestoreSession` restores camera/render/rotation/recipe with `ActiveCatalog == nullptr` (`sessionRestored == true`) and startup loads bundled `RealSky.bin` as display catalog **while keeping the session's saved `Rotation`** (the fallback rotation overwrite to metadata rotation only happens when `!sessionRestored`, `Composition.cpp:1166-1174`).
6. **Generation controls are editable immediately after `New`**: `EffectiveReadOnly()` explicitly returns `false` whenever `NewProceduralDraft_` is true (`GeneratorPresenter.cpp:70-75`), so even when the still-displayed previous catalog is a read-only real sky, generation sliders and `Generate Catalog` are unlocked during a new procedural draft. Then edit generation settings and click **Generate Catalog** (`Generate()`).

Remaining workflow steps after `New`:
1. Edit `generation.*` sliders or `Randomize Seed` — because `NewProceduralDraft_` is true, `EffectiveReadOnly()` is `false` so generation controls are editable without unlocking the previously displayed catalog. Editing draft settings while no job is running sets `Generation_` to `Pending` (`status.generationPending` hint shown) when `Recipe_` differs from `BaseRecipe_`, or `Idle` (`status.ready`) if equal to base (`SetGenerationSettings`, `GeneratorPresenter.cpp:385-400`).
2. Click **Generate Catalog**. On accepted submission the worker starts on `StandardGenerationExecutor`; the previous sky continues rendering during work. On accepted completion the newly generated procedural catalog becomes active (`ActiveCatalog_`), `ActiveCatalogPath_` is empty (unsaved), `IsDirty_` becomes `true` (so **Save** is enabled and saving routes through **Save As** dialog when no path yet), `NewProceduralDraft_` becomes `false`, and `IsDirty` shows unsaved state.
3. Use **Save As...** to choose a `.bin` destination. Generation result has default procedural metadata: display name `Procedural Sky`, origin `Procedural`, `ReadOnly = false`, rotation `(0, 0, 0)` in `Metadata().Rotation` (your current view `Rotation_` is preserved by completion and written into saved metadata when you Save). To bake your view rotation into the generated catalog on disk, adjust rotation sliders first, then Save As (or let save write current `Rotation_` automatically — `BuildSaveSnapshot` always writes `metadata.Rotation = Rotation_`).
4. If you exit without saving the generated catalog, the `.bin` is not auto-written to a folder — session persistence stores only `session.ActiveCatalogPath` (empty for unsaved catalogs), recipe draft, render settings, camera, and rotation (`session.json`); on next launch the generator restores those session values and falls back to bundled `RealSky.bin` as the displayed catalog when `ActiveCatalogPath` is empty (§1.4).

### 6.2 Load workflow (`.bin` catalog load)

Ways to load a catalog:
- **File -> Load Catalog...** or **Ctrl+O**: opens native Open dialog (`Open Catalog`, filter `TheStars Catalog (*.bin)|*.bin`), calls `presenter.LoadCatalog(chosen)`. Cancel in dialog is quiet (`Cancelled`, no status/error change).
- **Catalog list double-click** on a row in the Star Catalog list or selecting a row and clicking **Load** (`catalog.load`): sets `actions.LoadCatalogPath` -> `presenter.LoadCatalog(path)` (`Composition.cpp:1455-1462`). On success composition also calls `presenter.SetRotation(loadedView.ActiveCatalog->Metadata().Rotation)` (`:1458, 1472`) so the rotation sliders match the loaded catalog's saved rotation.

`GeneratorPresenter::LoadCatalog` (`GeneratorPresenter.cpp:124-160`) behavior:
- Calls `InvalidateGenerationForExternalChange()` first — **cancels/invalidate any running generation job** so late results cannot overwrite the loaded catalog.
- Sets `CatalogState_ = CatalogLoadState::Loading` and `StatusStringId_ = "status.loadingCatalog"` before loading, then loads through `CatalogLoader` (`StrcCatalogRepository` decode + `CatalogValidator` + `CatalogPublisher` publishing, which mints a fresh nonzero runtime `CatalogId` because STRC files don't store runtime `CatalogId` — see [CATALOGS.md](CATALOGS.md) §1.5).
- **Failure**: `ActiveCatalog_`, `ActiveCatalogPath_`, previous stars on screen, and previous protection/unlock flags are **preserved** (assignment happens only after load succeeds); sets `CatalogState_ = Error` and `StatusStringId_ = "error.catalogLoad"` and records error (`Failed to load catalog <path>: <message>` notification and `LastError_`, which opens the error modal). Composition only calls `SetRotation` when `LoadCatalog` returned `HasValue()`, so rotation slider also stays unchanged on failed load.
- **Success**: sets `ActiveCatalog_` to new published catalog, `ActiveCatalogPath_ = path`, `CatalogState_ = Ready`, `ProtectionUnlocked_ = false` (any temporary unlock from previous catalog does **not** carry over), `NewProceduralDraft_ = false`, `IsDirty_ = false`, `RotationDirty_ = false` (rotation then set to metadata rotation by composition), `Generation_ = GenerationState::Idle`, clears `LastError_`, and sets `status.catalogLoaded` with Success notification `"Loaded <DisplayName> (<starCount> stars)."`.
- **Recipe draft note**: loading an `.bin` file sets `BaseRecipe_ = Recipe_` and `Generation_ = Idle` — it **does not** overwrite your current recipe draft `Recipe_` from the binary, because STRC stores only 8 legacy `genParams` and seed, not the complete 22-field recipe (see [CATALOGS.md](CATALOGS.md) §1.3). To load a full 22-field recipe into the draft use **File -> Load Generation Recipe...** (enabled only when `!state.ReadOnly` — so for a loaded read-only real-sky catalog, click **Unlock for Editing** or start a New draft first; menu item is disabled while read-only).

### 6.3 Generate, worker supersession, Cancel, pending drafts, and clean shutdown

Generation runs on a background worker (`StandardGenerationExecutor` behind `GenerationJobQueue`, owned by composition root and passed to `GeneratorPresenter`). Presenter pumps `GenerationJobQueue` once per frame on the owner/UI thread (`PumpGeneration`) — worker completion callbacks only enqueue/buffer completion in the queue; catalog publication (`CatalogPublisher`), presenter completion state changes, notification delivery, and renderer `SetCatalog` upload all happen on the owner thread.

**Generate Catalog button (`Generate()`) rules** (`GeneratorPresenter.cpp:454-499`):
- Rejected without submitting (and **without** cancelling an already-running job) when:
  - generation already shut down (`InvalidInput` `"Generation is shut down."` field `"shutdown"`),
  - catalog is effectively read-only (`InvalidInput` `"Catalog is read-only; unlock before generating."` field `"readOnly"`) — note UI `Generate` button is also disabled whenever `state.ReadOnly` is true,
  - recipe draft fails `GenerationSettingsValidator` (`StatusStringId_ = "error.invalidSettings"`, `RecordFailure` with `"Invalid settings: <detail>"` notification and `LastError_` -> error modal).
  - queue submission itself fails (e.g. queue rejected/invalid): `LastGeneration` state IDs are **not** changed before `Queue_->Submit` succeeds, so a rejected submission does not clobber the running job's tracking (`ActiveGenerationJobId_` stays unchanged on failure). (Normal UI `Generate` is enabled whenever `CanGenerate` is true, including while running.)
- **Newest request wins**: when submission succeeds while a job is already running, `Queue_->Submit` cancels the running job cooperatively and retains only the newest pending recipe; presenter overwrites `ActiveGenerationJobId_` and `GenerationRequestId_` with the new job ID, records `GenerationSubmitTime_ = steady_clock::now()`, stores `SubmittedRecipe_ = Recipe_`, sets `Generation_ = Running`, `GenerationProgress_ = 0.0`, and `StatusStringId_ = "generation.generating"`. Generate button label stays `Generate Catalog` (the `Generating...` text `generation.generating` appears on the line below buttons while `Generation == Running`).
- **Editing settings during a run**: changing generation sliders while `ActiveGenerationJobId_ != 0` updates `Recipe_` and keeps `Generation_ = Running` and `StatusStringId_` `"generation.generating"` (`SetGenerationSettings` lines 385-390) — editing draft settings does **not** cancel or auto-restart the running job. The running job's submitted recipe `SubmittedRecipe_` is tracked separately from both the editable draft `Recipe_` and `BaseRecipe_`.
- **Completion filtering**: `ApplyGenerationCompletion` ignores any outcome when `ActiveGenerationJobId_ == 0` (cleared by cancel/New/Load/shutdown), `jobId != ActiveGenerationJobId_` (stale/superseded request ID), or `Generation_ != Running`. Superseded, stale, duplicate, and late completions therefore never replace the active catalog, base recipe, notifications, or error state.
- **Accepted success** (`ApplyGenerationCompletion` lines 595-619):
  - `ActiveCatalog_ = catalog` (generated snapshot), `CatalogState_ = Ready`, `NewProceduralDraft_ = false`, `ActiveCatalogPath_.clear()` (no file path yet — unsaved), `IsDirty_ = true`, `RotationDirty_ = false`.
  - `BaseRecipe_ = SubmittedRecipe_` (submitted recipe becomes new base recipe), then `Generation_ = RestingGenerationState()`: `Pending` if `Recipe_` (editable draft) still differs from `BaseRecipe_` (because you edited draft settings during the run), else `Idle`. Thus unapplied draft edits are kept and marked Pending with hint text instead of being overwritten or discarded. `GenerationProgress_ = 1.0`.
  - Records `LastGenerationElapsedMs_` and `LastGenerationElapsedValid_ = true` (see metric definition below), clears `LastError_`, sets `StatusStringId_ = "status.generationComplete"`, and emits Success notification `"Generated <count> stars in <roundedMs> ms."` (`roundedMs` = `llround(elapsedMs)` clamped `>= 0`) with `{count}` and `{milliseconds}` filled. View `Rotation_` is not overwritten by completion (set to `0/0/0` if you clicked New, or whatever view rotation you had); generated catalog's `Metadata().Rotation` is `(0,0,0)` until you Save (Save writes current `Rotation_` into saved metadata).
- **Cancel (`CancelGeneration()`)** (`GeneratorPresenter.cpp:501-512`, `ApplyQuietCancelledState` lines 535-542):
  - If `ActiveGenerationJobId_ == 0`, returns `Success` immediately as a no-op.
  - Otherwise clears `ActiveGenerationJobId_ = 0`, calls `Queue_->CancelCurrent()` (cooperative cancellation request to worker/queue), and applies quiet cancelled state: `Generation_ = RestingGenerationState()` (`Pending` if draft differs from `BaseRecipe_`, else `Idle`), `GenerationProgress_ = 0.0`, **`LastError_.reset()`** (clears any prior error so no error modal opens), `StatusStringId_ = "status.generationCancelled"`, and an **Info** notification `Generation cancelled.`.
  - Cancel is **quiet**: no error dialog, no `LastError` entry, and previous `ActiveCatalog_`, `ActiveCatalogPath_`, `IsDirty_`/`RotationDirty_` flags are preserved. Worker outcomes returning `ErrorCode::Cancelled` route through the exact same `ApplyQuietCancelledState()` path (`:565-569`). Prior `LastGenerationElapsedMs_`/`LastGenerationElapsedValid_` are **not** overwritten on cancel (previous completed generation latency stays available).
- **Generation failure (non-cancel)** (`ApplyGenerationCompletion` lines 568-593): preserves previous `ActiveCatalog_`, `ActiveCatalogPath_`, dirty flags, and publisher snapshot (`ActiveCatalog_` not assigned in failure branch). Sets `GenerationProgress_ = 0.0` and `Generation_ = RestingGenerationState()` (`Pending` if unapplied draft else `Idle`), records `LastError_` and error notification (`Invalid settings: ...` for `InvalidSettings` code, else `Generation failed: <message>` -> error modal displays `Message`). Returns to Idle/Pending by unapplied draft (lines 580-582 set `StatusStringId_` to `status.generationPending`/`status.ready`/`status.noCatalog` after failure recording for non-invalid-settings outcomes while `LastError_` remains set for modal).
- **External invalidation actions**: `NewProceduralSky`, `LoadCatalog` (and session restore `RestoreSession`) and shutdown call `InvalidateGenerationForExternalChange()` or `ShutdownGeneration()` which clears `ActiveGenerationJobId_` and requests queue cancellation if a job was active (`Composition` / presenter lines 620-636). `InvalidateGenerationForExternalChange` resets `Generation_ = RestingGenerationState()` and only updates status/progress when a job was active (`hadActive`); it does **not** emit `status.generationCancelled`. Save/Export/Settings/recipe-load actions do **not** invalidate generation (`LoadRecipe` leaves a running job running and updates `Recipe_`, keeping `Generation_ = Running`).
- **Generation progress and elapsed latency definitions**:
  - `GenerationProgress` is `0.0` on New/submit/failure/cancel and `1.0` after accepted success — there is **no** per-percent progress bar (binary progress value only; `generation.generating` text and `Pending` hint convey state).
  - `LastGenerationElapsedMs` (`LastGenerationElapsedValid`) is measured with `std::chrono::steady_clock` from right after `Queue_->Submit` returns success (`GenerationSubmitTime_` set after submit call at line 490 — line ref: `GenerationSubmitTime_ = std::chrono::steady_clock::now()` immediately after accepted `Queue_->Submit`) to owner-thread `ApplyGenerationCompletion` entry on **accepted success only**. It is **submission-to-owner-completion (drain) delivery latency** in milliseconds: includes worker execution time, safe-point/cancellation checks, queue completion buffering, and up-to-one-frame owner pump scheduling delay. It is **not** isolated generator-loop CPU time and **not** GPU timing. On failure/cancel this value is not updated.

**Clean exit and shutdown** (`ShutdownGeneration`, `GeneratorPresenter.cpp:523-539`, and `Composition.cpp` `savePersistenceOnExit` lines 1746-1845):
- Clean exit is triggered by **File -> Exit**, clicking window close **X**, or automatic exit after `--smoke` completes. (`Esc` only releases mouse capture and does not exit; `Ctrl+Q` is not bound.)
- Clean-exit persistence lambda (`savePersistenceOnExit`) calls `presenter.ShutdownGeneration()` **first**: sets `ActiveGenerationJobId_ = 0`, `Generation_ = Idle`, `GenerationProgress_ = 0.0`, removes queue completion listener (`Queue_->SetCompletionListener({})`), and calls `Queue_->Shutdown()` once (joining/shutting down executor so worker threads are joined before settings/session persistence). `ShutdownGeneration()` is idempotent (`ShutdownGenerationCalled_` flag) and wrapped in `noexcept` with catch-all guard; presenter/queue/executor destructors repeat idempotent cleanup on any exit path.
- Then it clamps and applies final `ApplicationSettings` (`Window.ClientWidth` to `1024..16384`, `Window.ClientHeight` to `640..16384`, `Window.SettingsPanelWidth` to `320..520`, `UiScale` to applied UI scale percent, `Vsync` preserved; in `--smoke` it forces deterministic saved `FaceSize=512`, `ClientWidth=1600`, `ClientHeight=900`, `SettingsPanelWidth=380`), syncs `inputRouter.CameraState()` into presenter `ViewportCamera` (`SetViewportCamera`), validates via `SetApplicationSettings` (failure prints `TheStars Generator error (cleanExitPersistence): updated ApplicationSettings failed validation` to stderr and exits `1`), creates `<appDataRoot>/TheStars` directory (failure prints diagnostic and exits `1`), and saves `settings.json` (`SaveSettings(path, overwrite=true)`) and `session.json` (`SaveSession(path, overwrite=true)`) atomically. Save failure prints `PrintError("cleanExitSaveSettings", ...)` or `PrintError("cleanExitSaveSession", ...)` and exits `1` (`:1783-1797, 1835-1841`).
- After persistence it detaches input router from window (`window->SetInputRouter(nullptr)`), destroys renderer (`renderer.reset()`), calls `window->Shutdown()` (tears down ImGui backends/context, RTV, swapchain, flushes context, resets context/device, destroys HWND, unregisters window class; in `--smoke` verifies `window->IsShutdownClean()` or exits `1` with `TheStars Generator error (smokeShutdown): window/class/D3D11/ImGui teardown not clean`). Only then does `--smoke` print the exact success line and return `0` (interactive returns `interactiveResult` which is `0` on normal clean exit, `1` if loop failed earlier — `Composition.cpp:2766`).
- Force-closing process (Task Manager End Process, crash, power loss) bypasses clean-exit settings/session writes, but any `.bin`/`.json`/PNG files already saved via Save/Export remain intact on disk due to atomic writes.

### 6.4 Save, Save As, rotation persistence, and explicit unlock

Definitions (`GeneratorPresenter.cpp`):
- `EffectiveReadOnly()` = `false` when `NewProceduralDraft_` is true; otherwise `ActiveCatalog != nullptr && ActiveCatalog->Metadata().ReadOnly && !ProtectionUnlocked_` (`:70-77`). View `state.ReadOnly` is `EffectiveReadOnly()`.
- `ProtectionUnlocked_` is temporary in-memory unlock state: set `true` by `UnlockActiveCatalog()` (Unlock confirmation button), cleared `false` by `ProtectActiveCatalog()` (re-checking `Read-Only Protection` checkbox), cleared by successful Save, and reset to `false` on `LoadCatalog`, `NewProceduralSky`, and `RestoreSession`. It is never written directly to `session.json`.

**Save vs Save As decision tree** (composition `applyViewActions` lines `1476-1499`, `handleCatalogTargetPath` lines `1376-1393`, `saveOverwriteTarget` lines `1355-1375`):
- UI Save button / `file.saveCatalog` menu / Ctrl+S -> `kViewActionSaveCatalog`:
  - Handler checks `if (!current.ReadOnly)` (`current.ActiveCatalog != nullptr` implied by view/UI).
  - If `current.ActiveCatalogPath` is empty -> opens **Save As** file dialog (`chooseSaveAsAndHandle`).
  - Else if `fileExists(current.ActiveCatalogPath)` -> shows **overwrite confirmation modal** (`confirm.overwrite` = `Overwrite existing files?` with buttons `Overwrite` and `Cancel`; `PendingOverwriteKind::ActiveCatalog`) before saving.
  - Else saves directly with `presenter.SaveActiveCatalog(false)` (`overwrite = false`).
  - `Cancel` in overwrite modal (`common.cancel`) sets `kViewActionOverwriteCancelled` which just clears `pendingOverwrite` — no file written, no error recorded.
- Save As (`file.saveCatalogAs` menu or `catalog.saveAs` button) -> `chooseSaveAsAndHandle`: native Save File dialog titled `Save Catalog As` with suggested `<ActiveDisplayName>.bin` (or `MyStarfield.bin` when display name empty). If chosen target exists -> overwrite confirmation modal (`PendingOverwriteKind::CatalogPath`, `path` = chosen path); else `saveOverwriteTarget(..., overwrite=false)` -> `presenter.SaveCatalogAs(target, overwrite)`.

**Presenter-level checks and `BuildSaveSnapshot`** (`GeneratorPresenter.cpp:179-278`):
- `SaveActiveCatalog(overwrite)`:
  - No active catalog -> `InvalidInput` `"No active catalog to save."` field `"catalog"`.
  - `ActiveCatalogPath_` empty -> delegates to `SaveCatalogAsDialog(overwrite)` (suggested `<DisplayName>.bin` or `"MyStarfield.bin"`; Cancel quiet).
  - `EffectiveReadOnly()` true -> `InvalidInput` `"Catalog is read-only; unlock before saving in place or use Save As."` field `"readOnly"`.
  - Else calls `SaveCatalogToPath(ActiveCatalogPath_, overwrite)`.
- `SaveCatalogAs(path, overwrite)`:
  - No active catalog -> `"No active catalog to save."` field `"catalog"`; empty `path` -> `"Save path is empty."` field `"path"`.
  - `EffectiveReadOnly() && path == ActiveCatalogPath_` -> `InvalidInput` `"Catalog is read-only; choose a different path to save a copy."` field `"readOnly"` (protected in-place save rejected at presenter too; note UI overwrite confirmation happens before presenter call, so choosing the same protected path in Save As dialog and confirming overwrite still hits this presenter refusal and shows the error modal without modifying the file).
  - Else `SaveCatalogToPath(path, overwrite)` — **protected Save As to a different path is allowed** and produces a protected copy.
- `BuildSaveSnapshot()` (`:224-234`):
  - Copies `ActiveCatalog_->Metadata()` and sets `metadata.Rotation = Rotation_` (**always** writes current view rotation into saved catalog metadata).
  - Sets `metadata.ReadOnly = false` **iff** `ProtectionUnlocked_` is true (explicit unlocked save persists unlocked `ReadOnly = false`); otherwise preserves `metadata.ReadOnly` (protected Save As copy keeps `ReadOnly = true`).
  - Constructs `Catalog` preserving in-memory `ActiveCatalog_->Id()` (`CatalogId`), `ActiveCatalog_->Stars()` (all star records and `SourceRecordId` values unchanged in memory), and `ActiveCatalog_->RecipeVersion()`. All other metadata fields (`DisplayName`, `Origin`, `HeroCount`, `HasCustomName`, `CreatedUtc`, `SourceName`/`SourceVersion` in-memory only, `GenerationSeed`, `GenerationParams`) preserved from source metadata.

**On-disk format and reload identity**: `CatalogSaver_` -> `StrcCatalogRepository::Save` encodes to **STRC v6** (`ExportVersion = 6`) and writes via `WindowsFileSystem::WriteAtomic` (atomic temp file + `CloseHandle` check + `MoveFileExW`). STRC binary stores rotation in bytes `52..63`, `ReadOnly` and `HasCustomName` and `IsProcedural` flags in header, and stars/legacy `hip` fields — **not** `CatalogId`, not `SourceName`/`SourceVersion`/`DataLicense`/`RecipeVersion`, and not full 22-field recipe (`INTEGRATION.md` §5 and [CATALOGS.md](CATALOGS.md) §1.3–1.5). **Reloading a saved `.bin` from disk mints a new runtime `CatalogId`** when loaded through `CatalogLoader`/`CatalogPublisher` (fresh `CatalogId` from `CatalogIdentityFactory`), while preserving saved `Metadata().Rotation`, `ReadOnly`, display name, and star records/source IDs per STRC round-trip rules. In the current session after Save, `Publisher_->Publish(toSave)` publishes `toSave` with its nonzero `CatalogId` (preserved because `Id()` is nonzero — `CatalogPublisher` mints only when `Id()` is `{0,0}`).

**Failure vs success state handling** (`SaveCatalogToPath`):
- **Write failure** (`CatalogSaver_.Save` fails): `StatusStringId_ = "error.catalogSave"`, records failure notification `"Failed to save catalog <path>: <error>"` and `LastError_` -> error modal. Prior `ActiveCatalog_`, publisher snapshot, `ActiveCatalogPath_`, `ProtectionUnlocked_`, `IsDirty_`, and `RotationDirty_` are **unchanged**. Prior file content on disk is untouched if atomic write failed before move.
- **Publication failure after file write** (`Publisher_->Publish(toSave)` fails after `Save` succeeded): file is already written to disk, but presenter keeps prior `ActiveCatalog_`, `ActiveCatalogPath_`, dirty flags and `ProtectionUnlocked_` unchanged, and records `Failure` with `error.Message` prefixed `"Catalog file written to <path> but active snapshot publication failed: <detail>"` (`:246-257`). Treat disk file as written if checking filesystem after this rare error.
- **Success**: `ActiveCatalog_ = savedSnapshot`, `ActiveCatalogPath_ = path`, `IsDirty_ = false`, `RotationDirty_ = false` (rotation edit cleanly saved — reverting dirty independently tracked via `RotationDirty_`), `ProtectionUnlocked_ = false` (temporary unlock reset). Updates metadata of matching entry in `CatalogEntries_` (`entry.Path == path`) so catalog list `[RO]` prefix reflects new protection state. Clears `LastError_`, sets `StatusStringId_ = "status.catalogSaved"`, and emits Success notification `"Catalog saved to <path>."` (also shown for `5000 ms` as bottom-left toast).
- Save writes only the `.bin` catalog file — it does **not** immediately write `settings.json` or `session.json` (those are written at clean exit). After explicit unlocked save (`ProtectionUnlocked_` was true), the saved `.bin` has `ReadOnly = false` so future loads from that path are editable without re-unlocking; after protected Save As copy, the new copy's `.bin` has `ReadOnly = true`.

## 7. Session (`session.json`), Settings (`settings.json`), Persistence, and Dialogs

### 7.1 Storage locations and schema versions

- Interactive mode app-data base (`ResolveAppDataBase`, `Composition.cpp:255-272`): environment variable `APPDATA` if set and non-empty; otherwise `SHGetKnownFolderPath(FOLDERID_RoamingAppData)`; otherwise temp fallback. Files are always in `<appDataBase>/TheStars/`:
  - `<appDataBase>/TheStars/settings.json` (application settings, `schemaVersion` integer `1`).
  - `<appDataBase>/TheStars/session.json` (session state, `schemaVersion` integer `1` and `algorithmVersion` integer `1`).
- Tests/automated sessions isolate state by setting process `APPDATA` to a temp directory (and `THESTARS_SMOKE_APPDATA_DIR` in `--smoke`, which overrides the smoke base directory so files are `<THESTARS_SMOKE_APPDATA_DIR>/TheStars/settings.json` and `session.json`).
- Both repositories (`JsonSettingsRepository`, `JsonSessionRepository` over `WindowsFileSystem`) write via `WindowsFileSystem::WriteAtomic` (checked temp write/flush/close and atomic move with `MOVEFILE_REPLACE_EXISTING` since clean exit passes `overwrite = true`). Clean exit creates `<appDataBase>/TheStars` directory if missing (`std::filesystem::create_directories` at `Composition.cpp:1776`); startup read does not create files when missing (missing files simply leave defaults/bundled catalog in effect).
- JSON files are never written to the current working directory. Schema files in repository: `assets/config/settings.schema.json`, `assets/config/session.schema.json` (both Draft 2020-12 with `additionalProperties: false`). Both are also installed under `<install-prefix>/assets/config/` by `packaging.cmake`.

### 7.2 JSON fields and defaults

**`settings.json`** (`settings.schema.json`): required root key is only `"schemaVersion"` (`const 1`); every other preference key defaults when omitted (`JsonSettingsRepository` loads defaults then overlays present fields; validation via `ApplicationSettingsValidator`):

| JSON key | Type | Default | Allowed values / bounds |
|---|---|---|---|
| `schemaVersion` | integer | `1` (required) | `1` only (other versions rejected -> settings fallback to defaults) |
| `application.uiScale` | integer | `100` | enum `100`, `125`, `150`, `200` |
| `application.vsync` | boolean | `true` | `true`/`false` |
| `export.faceSize` | integer | `1024` | enum `256`, `512`, `1024`, `2048`, `4096` |
| `export.format` | integer | `0` | enum `0` (PNG) |
| `export.includeRecipe` | boolean | `true` | `true`/`false` |
| `export.outputFolder` | string | `""` | Path string; `""` means unset -> startup resolves `Documents/TheStars/Exports` via `ResolveDefaultExportFolder` (`SHGetKnownFolderPath(FOLDERID_Documents)` else `%USERPROFILE%/Documents` + `TheStars/Exports`) and stores that resolved path in presenter options (`Composition.cpp:1135-1147`); last saved non-empty folder restored from settings |
| `performance.gpuTimings` | boolean | `true` | `true`/`false` — controls GPU timestamp collection via `SetGpuTimingEnabled` (not just visibility) |
| `window.clientWidth` | integer | `1600` | schema minimum `1024` (composition also clamps session window client size on startup/exit to `1024..16384`) |
| `window.clientHeight` | integer | `900` | schema minimum `640` (composition clamps to `640..16384`) |
| `window.settingsPanelWidth` | integer | `380` | integer range `320–520` |

`assets/config/default_settings.json` in the repository contains exactly those 11 keys with the defaults above.

**`session.json`** (`session.schema.json`):
- Required root keys: `"schemaVersion"` (`1`), `"algorithmVersion"` (`1`), `"camera"`, `"activeCatalogPath"`, `"renderSettings"`, `"recipe"`. Optional `"rotation"` (`{ "x": ..., "y": ..., "z": ... }`, defaults `{0,0,0}` when omitted). No extra root keys (`additionalProperties: false`).
- `"algorithmVersion"` must be `1` and match embedded `recipe.algorithmVersion` and `recipe.settings["generation.algorithmVersion"]` (schema description; checked on load by `JsonSessionRepository`/validator). Unsupported versions are rejected (no migration) -> `RestoreSession` fails and startup falls back to bundled `RealSky.bin` and defaults (`Composition.cpp:1153-1168`).
- `"camera"`: object `{ "yawDegrees": number, "pitchDegrees": number, "verticalFovDegrees": number }` with `verticalFovDegrees` in `1` to `100` degrees. (Camera basis is not stored — reconstructed via `ViewportCameraState`.)
- `"activeCatalogPath"`: string path of saved/loaded catalog file (`""` if unsaved/empty). On restore `RestoreSession` loads this catalog from disk if non-empty; if empty or load fails it falls back to bundled real sky (§1.4). **Unsaved generated catalogs are not auto-saved to disk** — only catalogs with a non-empty `ActiveCatalogPath_` (loaded from file or previously saved) are reloaded by path on next launch. (During a session, `LoadCatalog` sets `ActiveCatalogPath_` to the loaded file path, and generation success clears `ActiveCatalogPath_` to empty.)
- `"rotation"`: `{ "x": number, "y": number, "z": number }` view rotation in degrees (each validated in `[0, 360]` by `SessionStateValidator` — error `"Rotation X must be finite and within [0, 360] degrees."` etc., fields `catalog.rotationX/Y/Z`). Note `SaveSession` also uses `session.Rotation = Rotation_` (`GeneratorPresenter.cpp:938`). On valid session restore `Rotation_ = session.Rotation` is restored directly.
- `"renderSettings"`: object with **all 11** `render.*` descriptor keys: `"render.angularSigma"`, `"render.bloomIntensity"`, `"render.bloomMode"`, `"render.bloomThreshold"`, `"render.dimmingPreview"`, `"render.exposure"`, `"render.extinctionPreview"`, `"render.legacyPixelSigma"`, `"render.outputTransform"`, `"render.starSizeMode"`, `"render.toneMapping"` (these are descriptor IDs). Bounds follow `SettingDescriptor` API bounds (`LegacyPixelSigma` `0.5–4`, `AngularSigma` `1–2`, `BloomThreshold` `0–0.1`, `BloomIntensity` `0–2`, `Exposure` `-2..8`, previews `0–2`). Fresh default session has `RenderSettings{}` (`Legacy` `0.5 px`, `SoftHdr`, `ACES`, `sRGB`, `Exposure=3`, etc.). The four enum fields are serialized as **JSON integers** (`static_cast<int>` at `JsonSessionRepository.cpp:728-731` and read via `TryReadInt` requiring 32-bit integers at `:622-636`): `render.starSizeMode` (`0` = Angular, `1` = Legacy), `render.bloomMode` (`0` = Classic, `1` = SoftHdr), `render.toneMapping` (`0` = Off, `1` = ACES), `render.outputTransform` (`0` = Linear, `1` = Srgb). Non-enum float fields are numeric JSON floats/ints within bounds.
- `"recipe"`: complete embedded recipe JSON object `{ "schemaVersion": 1, "algorithmVersion": 1, "settings": { ... all 22 generation.* keys ... } }` (same format as recipe JSON files in [CATALOGS.md](CATALOGS.md) §4.2).


### 7.3 Native dialogs (Win32 implementations and Cancel semantics)

All dialogs are modal to the main generator window HWND (`hwndOwner = Owner_` set from generator window handle — keeps dialogs in front of owner and focused, avoiding orphaned background dialogs) and use `4096` `wchar_t` path buffers (`kDialogPathCapacity = 4096` in `src/Infrastructure/Generator/Win32FileDialog.cpp:22`).

| Dialog function | Win32 API and flags | Used for | Cancel result and quiet handling |
|---|---|---|---|
| `Win32FileDialog::OpenFile` (`:141-174`) | `GetOpenFileNameW` with flags `OFN_EXPLORER \| OFN_NOCHANGEDIR \| OFN_FILEMUSTEXIST \| OFN_PATHMUSTEXIST \| OFN_HIDEREADONLY` | Load Catalog (`Open Catalog` title), Load Generation Recipe (`Load Generation Recipe`) | Returns `ErrorCode::Cancelled` (`16`), message `"Open file dialog cancelled"`, field `"dialog"` when `CommDlgExtendedError() == 0`. Presenter/load handlers detect `ErrorCode::Cancelled` and return quietly without `RecordFailure` or status/modal change (`LoadCatalogFromDialog`, `LoadRecipeFromDialog`). Non-zero `CommDlgExtendedError` maps to `ErrorCode::IoError` message `"Open file dialog failed (CommDlgExtendedError=<n>)"` field `"commonDialog"` -> shown as error. |
| `Win32FileDialog::SaveFile` (`:176-222`) | `GetSaveFileNameW` with flags `OFN_EXPLORER \| OFN_NOCHANGEDIR \| OFN_HIDEREADONLY`, `lpstrDefExt` set to extension parsed from filter (`.bin` -> `bin`, `.json` -> `json` default extension appended if user types bare filename without extension); `OFN_OVERWRITEPROMPT` is **not** set by Win32 flag — TheStars handles overwrite confirmation itself with its ImGui modal (`confirm.overwrite` / `Overwrite` / `Cancel`) | Save Catalog As, Save Generation Recipe | Returns `ErrorCode::Cancelled` (`16`), message `"Save file dialog cancelled"`, field `"dialog"` on user Cancel. Save As Cancel is quiet (`chooseSaveAsAndHandle` only reports non-Cancel errors at `Composition.cpp:1404-1408`); Save Recipe Cancel also ignores `ErrorCode::Cancelled` (`:1544-1548`). Non-Cancel dialog errors reported via `PrintError` to stderr AND `viewUi.SetExternalError` (error modal). `OFN_NOCHANGEDIR` prevents dialogs from changing process CWD. |
| `Win32FileDialog::ChooseFolder` (`:225-258`) | `SHBrowseForFolderW` (`BROWSEINFOW` with `hwndOwner`, `lpszTitle`, `ulFlags = BIF_RETURNONLYFSDIRS` — restricts selection to filesystem directories), `SHGetPathFromIDListW` to resolve path, `CoTaskMemFree(pidl)` to release PIDL memory on every non-null path | Browse catalog list folder (Star Catalog `Open Folder` button), choose export output folder (Export tab `Open Folder` button) | User Cancel returns `nullptr` PIDL -> `ErrorCode::Cancelled` (`16`), message `"Folder selection dialog cancelled"`, field `"dialog"`. Both callers check `chosen.Error().Code != ErrorCode::Cancelled` before reporting -> **folder picker Cancel is completely quiet** (no error modal, prior folder unchanged). Non-filesystem PIDL resolution failure returns `IoError` `"Folder selection returned a non-filesystem path"` field `"folder"` -> shown. |

String buffer limits on dialog inputs: embedded NUL rejected; suggested filename `>= 4095` wide chars returns `InvalidInput` `"Suggested file name exceeds Win32 path buffer"` field `"suggestedName"`.

## 8. Export Tab and Six-Face PNG Export

Export tab (`DrawExportTab`, `ImGuiGeneratorView.cpp:1224-1330`) — all settings stored in `settings.json` under `export.*`:

![Generator Export tab](images/export-view.png)

### 8.1 Controls (in exact draw order)

1. Heading `Export Cubemap` (`export.title`), label `Output Folder` (`export.outputFolder`) and resolved output folder path in muted text (empty string only if unset — startup fills default `Documents/TheStars/Exports` when settings leave it empty).
2. Folder picker button labeled **`Open Folder`** (`catalog.openFolder` string ID reused for button label): opens `ChooseFolder` folder dialog titled `Output Folder` (`UiText("export.outputFolder")`) -> on selection updates `ExportDefaults.OutputFolder` via `presenter.SetExportOptions` (validated by `ApplicationSettingsValidator`). Cancel quiet.
3. `Face Size` combo (`export.faceSize` label ID): selectable values `256`, `512`, `1024`, `2048`, `4096` (formatted decimal strings). Default `1024`.
4. `File Format` combo (`export.fileFormat` label ID): preview text `PNG` (`export.png` string ID); list has single `PNG` item (note current ImGui code `ImGui::Selectable(TextOf("export.png"), true)` renders the item without writing selection change — format is fixed PNG `Format = 0`). Persisted value `export.format = 0`. (String inventory note: `export.format` descriptor `UiStringId` alias is documented in `UiContractTests.cpp:340-352`.)
5. `Include Generation Recipe` checkbox (`export.includeRecipe`): default `true` (`ExportDefaults::IncludeRecipe = true`); toggling updates `ExportDefaults.IncludeRecipe`.
6. Section subheading `Export Settings` (`export.settings`).
7. Full-width `Export Cubemap` button (`export.start` text `Export Cubemap`, or `Exporting...` `export.exporting` text when `state.Export == ExportJobState::Running`). Enabled iff `state.CanExport` (`GeneratorStateView.cpp:40-44`): `ActiveCatalog != nullptr` AND `RenderSettingsValid` AND `FaceSize` one of `{256,512,1024,2048,4096}` AND `Format == 0` AND `OutputFolder` non-empty AND `Export != Running`.

### 8.2 Synchronous execution, rotation baking, and settings used

- Export runs **synchronously on the UI/owner thread**: clicking button sets `kViewActionStartExport` -> `runExportWithRotation(false)` (`Composition.cpp:1297-1353`). If view rotation `exportView.Rotation` differs from `exportView.ActiveCatalog->Metadata().Rotation` and an active catalog exists, it temporarily calls `renderer->SetCatalog(BuildCatalogWithRotation(*active, exportView.Rotation))` so cubemap faces bake your **current view rotation** (because `RenderCubemapFace` uses the catalog metadata rotation uploaded via `SetCatalog`), runs export inside a scope guarded by RAII `ScopedRendererCatalogRestore`, then restores the prior renderer catalog immediately (`restoreGuard.RestoreNow()`). If restoration fails, composition reports error and resets upload tracking so next frame re-uploads cleanly. When view rotation equals catalog rotation, it calls `presenter.StartExport(overwrite)` directly with **zero extra catalog re-uploads**.
- `GeneratorPresenter::StartExport` (`GeneratorPresenter.cpp:744-826`) is **synchronous** — it validates preconditions, sets `Export_ = ExportJobState::Running`, `ExportProgressCurrent_ = 0`, `ExportProgressTotal_ = 6`, `StatusStringId_ = "status.exportProgress"`, then calls `Exporter_->Export(request, onProgress)` **directly on the calling thread** before setting `Complete` or `Error` and returning. Consequences:
  - The UI thread is blocked inside `Export` for the duration of rendering six faces and encoding six PNGs — interactive window frames do not repaint continuously mid-export (Do not expect smooth animated progress bar during the synchronous call; progress text is updated in presenter fields via callback and rendered when view draws in `Running` state, e.g. scripted view tests).
  - Precondition failures before starting (`ActiveCatalog == nullptr` `"No active catalog to export."` field `"catalog"`, invalid `RenderSettings` validator error, empty output folder `"Export output folder must not be empty."` field `"outputFolder"`, unsupported face size `"Export face size must be 256, 512, 1024, 2048, or 4096."` field `"faceSize"`, non-PNG format `"Export format must be PNG (0)."` field `"format"`): sets `Export_ = Error`, `StatusStringId_ = "error.exportInvalid"`, records failure notification `"Export cannot start: <detail>"`, returns `Failure`. On runtime/export failure from coordinator: sets `Export_ = Error`, `StatusStringId_ = "error.exportFailed"`, records failure `"Export failed: <message>"` (`RecordFailure` builds its notification text from passed string) and returns `Failure`.
- Export request fields (`StartExport`): `OutputFolder` = `Settings_.Export.OutputFolder`, `CatalogDisplayName` = active `Metadata().DisplayName` (used for file base name — **not** necessarily filename of loaded `.bin`), `SourceCatalogId` = active `Id()`, `FaceSize` = export face size, `Format` = `0`, `IncludeRecipe` = settings flag, `Overwrite` = passed flag, `Settings` = current `Render_` (`RenderSettings` preview values), `Recipe` = optional snapshot of current draft `Recipe_` when `IncludeRecipe` is true.
  - **Recipe content warning**: the optional exported `<base>.recipe.json` contains the presenter's current editable recipe draft `Recipe_` (complete 22-field JSON recipe), even when exporting a real-sky catalog whose stars came from HYG rather than that recipe (for real sky default `Recipe_` is the default generation recipe unless edited/loaded). Export recipe JSON records the draft generation recipe for reproducibility of procedural authoring, not an inverse reconstruction of a real-sky catalog.
  - `RenderSettings` used for export are your current view `RenderSettings` (e.g. `SizeMode`, `LegacyPixelSigma`/`AngularSigma`, `Exposure`, bloom, `Tonemapping`, `Output`, extinction/dimming). Internal cubemap `Render` calls are timing-suppressed (`D3D11Renderer` cubemap path sets `SuppressTiming = true` and restores it) so export never alters GPU timing ring, `GetStatistics()`, or `FrameTime` history.

### 8.3 Faces, filenames, and base-name sanitization

Faces are rendered and written in order `PX`, `NX`, `PY`, `NY`, `PZ`, `NZ` (`kExportFaces` = `PositiveX, NegativeX, PositiveY, NegativeY, PositiveZ, NegativeZ`; `kFaceSuffixes = {"PX", "NX", "PY", "NY", "PZ", "NZ"}` in `ExportCoordinator.cpp:19-27`; fixed `90°` square FOV face bases listed in [INTEGRATION.md](INTEGRATION.md) §5.5).

Output filenames in `OutputFolder`:
- Six PNGs: `<base>_PX.png`, `<base>_NX.png`, `<base>_PY.png`, `<base>_NY.png`, `<base>_PZ.png`, `<base>_NZ.png` (`ExportCoordinator.cpp:186-190`).
- Optional recipe JSON when `IncludeRecipe` is true: `<base>.recipe.json` (`:191-195`) — written **last**, after all six PNGs succeed (`:279-286`).

`base` computation (`SanitizeBaseName` and `IsValidDisplayName` in `ExportCoordinator.cpp:35-119`):
1. Raw display name must be non-empty and not consist solely of spaces and/or dots (`allSpacesOrDots` check).
2. `SanitizeBaseName`: replaces each byte `< 0x20` and characters `<`, `>`, `:`, `"`, `/`, `\`, `|`, `?`, `*` with `_` (other characters including non-ASCII UTF-8 bytes preserved), trims leading and trailing spaces and dots, and truncates to at most **80 UTF-8 bytes** (`kMaxBaseBytes = 80`) on a complete UTF-8 code-point boundary (never splits a multi-byte character).
3. Result must be non-empty, not `"."` or `".."`, and not a Windows reserved device base name (case-insensitive `CON`, `PRN`, `AUX`, `NUL`, `COM1`–`COM9`, `LPT1`–`LPT9`).
4. Otherwise fails with `InvalidInput` (`ErrorCode::InvalidInput`), field `"catalogDisplayName"`, message `"Catalog display name cannot form a safe filename"` (`ExportCoordinator.cpp:163`). Note embedded control characters already replaced with `_`, so e.g. a name containing `/` becomes `_` rather than creating subfolders.

Output directory handling: `ExportCoordinator` creates `OutputFolder` and parents with `std::filesystem::create_directories` if missing (`:220`) — export **does** create its output folder automatically (unlike `TheStarsGenerate` and `convert_hyg.py`). If directory creation/access fails or path is not a directory, fails with `FileWriteFailed` `"Failed to create or access export output directory"` field `"outputFolder"` (`Path` = folder).

Also pre-validated: all computed output paths (6 PNGs + optional recipe) compared lowercase-normalized for duplicates — collision fails with `InvalidInput` `"Export computed duplicate output file paths"` field `"outputPaths"`.

### 8.4 PNG encoding format and color pipeline

`WicImageEncoder` (`src/Infrastructure/Export/WicImageEncoder.cpp`) uses Windows Imaging Component (WIC):
- Input float `ImagePixels` (`R32G32B32A32_FLOAT` readback from `RenderCubemapFace`) must have all finite channel values (`"Image channel values must be finite"`, field `"pixels"`, `ErrorCode::InvalidInput`). Each RGBA channel is clamped to `[0.0, 1.0]` and converted via `lround(clamped * 255.0)` to **8 bits per channel** (`WicImageEncoder.cpp:150-160`).
- Encoded with WIC PNG encoder (`CreateEncoder` PNG container), pixel format `GUID_WICPixelFormat32bppRGBA` (converted to `GUID_WICPixelFormat32bppBGRA` if WIC prefers BGRA pixel format GUID — both `32bpp` 8-bit/channel formats accepted at line 85) and PNG container compression — output files are **32-bit RGBA PNG images** (`width x height` matching `FaceSize`, top-down row order, opaque alpha from cubemap pixels = `1.0` -> `255`). PNG compression is lossless after the 8-bit quantization step.
- Encoder applies **no** tonemapping and **no** sRGB transfer curve of its own. Color appearance depends on `RenderSettings.Tonemapping` (`Tonemapping`) and `Output` used for `Render`:
  - Default generator render settings (`ACES` + `sRGB`) produce display-ready tonemapped, sRGB-encoded PNG pixels.
  - Choosing `Off` + `Linear` renders linear HDR values which then clamp to `[0,1]` at PNG quantization (values `> 1.0` become `255` and linear midtones look darker without sRGB encoding) — expected when deliberately exporting raw-clipped linear data, not recommended for preview PNGs unless handled externally.
- Write path uses `FileSystem_->WriteAtomic` after WIC encoding into an `HGLOBAL` memory stream -> `IStream::Stat`/`Seek`/`Read` into byte vector (`WicImageEncoder.cpp:192-307`): checked encoder `Initialize`/`WritePixels`/`Commit`/`EncoderCommit` at each stage with specific `MakeWicError` field/stage labels (`CoCreateInstance(WICImagingFactory)`, `CreateStreamOnHGlobal`, `CreateEncoder`, `Initialize`, `CreateNewFrame`, `FrameInitialize`, `SetSize`, `SetPixelFormat`, `WritePixels`, `FrameCommit`, `EncoderCommit`, `IStream::Stat`, `IStream::Seek`, `IStream::Read`). All `ComPtr` COM objects (`factory`, `stream`, `encoder`, `frame`, `converter` in decoder) and memory stream are RAII-released on every early return; `frame.Reset()` and `encoder.Reset()` are called before reading back the stream so PNG footer is finalized before reading (`:270-271`). Scoped COM init via `ScopedComInit` calls `CoUninitialize` on scope exit if it owned COM init (`:30-60`).

### 8.5 Overwrite handling, per-face atomicity, and partial-failure semantics

- Initial export attempt calls `runExportWithRotation(false)` (`overwrite = false`).
  - `WicImageEncoder` pre-checks `FileSystem_->Exists(path)` for each PNG **before** encoding that face (`WicImageEncoder.cpp:134-145`): if target PNG already exists and `overwrite == false`, returns `FileWriteFailed` with message `"Target file already exists and overwrite is false"` and field `"overwrite"` (and `Path` set to that PNG path).
  - `ExportCoordinator` returns failure through `AnnotateFailure(error, path, prefix)` (`ExportCoordinator.cpp:127-132`) which sets `error.Path = path` and prefixes `error.Message` with `"Face <SUF> [<i>/6]: "` **while preserving `error.Code` and `error.Field`** unchanged. Thus `Field` stays `"overwrite"`.
  - Composition checks `!exportRun.HasValue() && exportRun.Error().Field.has_value() && *exportRun.Error().Field == "overwrite"` -> dismisses presenter error (`presenter.DismissError()`) and opens the overwrite confirmation modal (`PendingOverwriteKind::Export`) instead of showing a raw failure modal on overwrite conflict (`Composition.cpp:1595-1603`).
  - On overwrite modal **Cancel**: clears `pendingOverwrite`, emits `kViewActionOverwriteCancelled` (no retry, no error). On **Overwrite**: calls `saveOverwriteTarget(target, overwrite = true)` -> `runExportWithRotation(true)` -> `presenter.StartExport(true)` / coordinator `request.Overwrite = true` -> `WicImageEncoder` with `overwrite = true` and recipe save with `overwrite = true` replace existing files atomically.
  - Save Recipe overwrite and catalog Save/Save As overwrite use the **same** modal text `Overwrite existing files?` with buttons `Overwrite` and `Cancel` (one shared modal instance `ShowOverwriteConfirm_`).
- **Per-file atomicity vs multi-file partial commit**: each PNG is individually written atomically (`WriteAtomic` temp -> flush -> close -> `MoveFileExW`) and optional recipe JSON is also written atomically (`JsonRecipeRepository` via `WriteAtomic`). So no individual target file is ever left half-written by an interrupted write. However, `ExportCoordinator::Export` writes **sequentially** in the loop (`:244-286`) without pre-checking all 6 output paths up front and without deleting/rolling back earlier faces of the current export on a later failure:
  - If overwrite is refused at face 1 (common fresh-export case where `_PX.png` already exists), no new PNGs from that attempt are written and all existing files remain byte-untouched (then UI prompts `Overwrite existing files?`).
  - If an export fails mid-sequence at face `k > 1` (e.g. render/map failure on face 3, or a non-checked collision between a pre-existing later face and `overwrite = false` when face 1/2 did not pre-exist), faces `1..k-1` of this run have already been committed and remain on disk, later faces are not attempted, and optional `.recipe.json` is not written (unless failure was after PNGs in recipe save — in that case all 6 PNGs remain written and recipe target prior file remains intact if recipe write failed before replace). Document workflows accordingly: for clean exports, choose a fresh/empty folder or confirm `Overwrite`.

### 8.6 Export progress and completion text (exact current display behavior)

- `ExportProgress` struct from coordinator has `Face` (`CubemapFace`), `Current` (`i+1` from `1..6`), `Total` (`6`), and `path` (`pngPaths[i]` passed via `progress` callback — presenter callback reads `progress.Face`, `progress.Current`, `progress.Total` only at `GeneratorPresenter.cpp:805-810`).
- In Export tab UI (`ImGuiGeneratorView.cpp:1313-1328`):
  - When `state.Export == ExportJobState::Running`: renders `status.exportProgress` = `"Exporting face {current} of 6: {face}."` with `{current}` replaced by `ExportProgressCurrent` and `{face}` replaced by suffix token (`PX`/`NX`/`PY`/`NY`/`PZ`/`NZ` via `FaceSuffix` — so text shows suffix code `PX`, e.g. `Exporting face 1 of 6: PX.`). Because export is synchronous on UI thread, interactive frames normally only draw before or after the call; view tests can draw `Running` state directly.
  - When `state.Export == ExportJobState::Complete`: current view code calls `ImGui::TextColored(UiPalette::Success, "%s", TextOf("status.exportComplete"))` **twice** with the raw string-table text `Exported six cubemap faces to {path}.` without substituting `{path}` (`ImGuiGeneratorView.cpp:1325-1326`) — so the Export tab's green completion line currently shows the literal `{path}` placeholder twice. (This is a current view display quirk documented as-is in C40; runtime UI code is intentionally unchanged.)
- Meanwhile the **status bar** and bottom-left **toast** do show properly formatted folder paths on completion: presenter sets `StatusStringId_ = "status.exportComplete"` and adds notification with `StringId = "status.exportComplete"` and formatted `Text` `"Exported six cubemap faces to <OutputFolder>."` (`GeneratorPresenter.cpp:821-825`); `FormatStatusText` finds the latest matching notification and displays its formatted `Text` in the status bar (`ImGuiGeneratorView.cpp:133-141`), and `DrawToast` shows the notification `Text` for 5 seconds.

## 9. Performance Tab and Statistics Mapping

Performance tab (`DrawPerformanceTab`, `ImGuiGeneratorView.cpp:1332-1400`):

![Generator Performance tab](images/performance-view.png)

### 9.1 Rows, order, formats, and visibility conditions

`stats` passed to the view is obtained through the generator's `RendererStatisticsSource` adapter (`Composition` passes statistics mapped from renderer `GetStatistics()` plus presenter CPU generation fields — `README.md:104` documents `MapCpuGenerationIntoStatistics` / `SnapshotWithCpuGeneration`). Label column width `max(150.0, availWidth * 0.52)`. Rows drawn in this exact order; invalid/omitted sections skip their rows entirely (rows below move up):

| Order | Row label (string ID) | Value format | Shown condition and source |
|---:|---|---|---|
| 1 | `Catalog Stars` (`performance.catalogStars`) | integer `%llu` | Always shown; uses `stats.CatalogStarCount` when `stats.CountsValid` else `state.ActiveStarCount` |
| 2 | `Visible Stars` (`performance.visibleStars`) | integer `%llu` | Always shown; uses `stats.VisibleStarCount` when `stats.CountsValid` else `0` (CPU visible count in current FOV after rotation compensation / culling — not total catalog stars) |
| 3 | `Resolution` (`performance.resolution`) | `"%u x %u"` | Always shown; `stats.TargetWidth` x `stats.TargetHeight` (set on successful `Render` — matches viewport target dimensions) |
| 4 | `CPU Generation` (`performance.cpuGeneration`) | `"%.1f ms"` | Shown **only** when `stats.CpuGenerationTimeValid` is true — omitted entirely on fresh startup until a generation has completed validly. `D3D11Renderer::GetStatistics()` itself always keeps `CpuGenerationTimeValid = false` (`0.0`); generator adapter populates it from presenter `LastGenerationElapsedMs` (submission-to-owner-drain latency, §6.3) |
| 5 | `Frame Time` (`performance.frameTime`) | `"%.2f ms"` | Shown only when `stats.FrameTimeValid` (false on first frame after create/reset or invalid interval) |
| 6 | `Frames Per Second` (`performance.fps`) | `"%.1f"` (no unit suffix) | Shown when `stats.FrameTimeValid` (`1000 / FrameTimeMs`, one decimal place) |
| 7 | `GPU Total` (`performance.gpuTotal`) | `"%.2f ms"` | Shown only when `stats.GpuTotalTimeValid` (a complete non-disjoint GPU query set published) |
| 8+ | Pass rows among `Star Splat`, `Bloom Prefilter`, `Horizontal Blur`, `Vertical Blur`, `Upscale`, `Composite` (IDs `performance.starSplat`, `performance.bloomPrefilter`, `performance.horizontalBlur`, `performance.verticalBlur`, `performance.upscale`, `performance.composite`) | `"%.2f ms"` each | Drawn inside `if (stats.GpuTotalTimeValid)` block, and each row drawn **only** when `stats.PassGpuTimeValid[i]` is true. In `Classic` only `Star Splat` and `Composite` are valid (so 2 pass rows); in `SoftHdr` 5 passes are active and drawn when total is valid (`Star Splat`, `Bloom Prefilter`, `Horizontal Blur`, `Vertical Blur`, `Composite`) while folded `Upscale` is invalid and its row is skipped (`performance-view.png` is a historical C40 pre-fold capture that shows the older 6-row SoftHdr layout) |

After value rows, always shown (while panel visible):
- `GPU Timings` checkbox (`performance.gpuTimings`): value from `state.Settings.GpuTimings` (`ApplicationSettings.GpuTimings`, default `true`, persisted in `settings.json` as `"performance.gpuTimings"`). Toggling sets `actions.ApplicationSettings` -> `SetApplicationSettings` validation. Composition applies it every frame with `renderer->SetGpuTimingEnabled(frameView.Settings.GpuTimings)` (`Composition.cpp:1724`); `D3D11GpuTimer::SetEnabled` is a no-op when value unchanged (`D3D11GpuTimer.cpp:182-195`). Disabling drops pending query tracking without draining and clears published GPU values immediately (so `GPU Total` and pass rows disappear on next draw while `Frame Time`/`Frames Per Second` keep updating).
- Full-width `Reset Statistics` button (`performance.reset`): emits `kViewActionResetStatistics` -> calls `renderer->ResetStatistics()` (`Composition.cpp:1633-1635`), which nonblockingly resets GPU timer state and sets `GetStatistics()` to `RenderStatistics{}` (`FrameSequence = 0`, `CountsValid = false`, timing fields invalid/`0.0`). Next `Render` increments `FrameSequence` from `0` to `1` and repopulates counts/dimensions with `FrameTimeValid` still false on that first frame. **`Reset Statistics` does not reset presenter generation job state or `LastGenerationElapsedMs_`/`LastGenerationElapsedValid_`**, so an already-valid `CPU Generation` row stays visible with the last completed generation's latency (consistent with `README.md:104`).

Timing interpretation warnings (full detail in [PERFORMANCE.md](PERFORMANCE.md)):
- `Frame Time` / `Frames Per Second` here is the **CPU-observed monotonic interval between consecutive successful `Render` sample points**, which in interactive mode includes present/vsync wait (`Present(vsync ? 1 : 0, 0)` at `Win32Window.cpp:661` — when `Vsync` is on, interactive FPS is vsync-paced toward refresh rate), ImGui UI drawing, and catalog sync work — it is **not** pure GPU frame time.
- `GPU Total` and pass rows are **deferred** GPU timestamps from up to 4 frames ago (ring capacity 4 in-flight frames): `GpuTimingsFrameSequence` (in C++ `GetStatistics()`) identifies which source `FrameSequence` published them (view does not display `GpuTimingsFrameSequence` text row — C++ consumers can read it; JSON benchmark records it in `measurement`/samples).
- GPU numbers on WARP are CPU software emulation timings, not hardware GPU timings; use hardware driver for meaningful GPU performance numbers.

## 10. Status Bar, Notifications, and String IDs Used by UI

- **Status bar** (`FormatStatusText`, `ImGuiGeneratorView.cpp:129-172`): if `StatusStringId` non-empty, searches `state.Notifications` from newest to oldest for a notification with matching non-empty `StringId` and non-empty `Text` and displays that notification's **already formatted `Text`** (so formatted counts/paths/times from presenter appear verbatim). Otherwise falls back to `TextOf(StatusStringId)` and substitutes tokens `{name}` (`ActiveDisplayName`), `{count}` (`ActiveStarCount` as integer), `{milliseconds}` (`llround(LastGenerationElapsedMs)`), `{current}` (`ExportProgressCurrent`), `{face}` (`FaceSuffix`), `{path}` (`ActiveCatalogPath` — note when `ActiveCatalogPath` empty, `{path}` becomes empty string), `{error}` and `{details}` (`LastError.Message` or `""`).
- **Toast**: latest non-error notification (`Severity != Error` and non-empty `Text`) displayed for 5 seconds in bottom-left viewport overlay (`DrawToast`).
- **Error modal**: triggered by `state.LastError` (presenter `RecordFailure` sets `LastError_`) or view `ViewError_` (`SetExternalError`) when overwrite modal is not open; shows raw `Error.Message` and optional `Error.Field`; single dismiss button labeled `Cancel` (`common.cancel`).
- Section 7 string inventory (all `184` IDs with used/CLI-constant/reserved classification, owners, and reasons) is in [VALIDATION.md](VALIDATION.md#section-7-string-inventory-and-audit). Reserved IDs (`app.title` used via wide literal instead, `catalog.defaultDisplayName`, `catalog.cancel`, `error.unsupportedCatalog`, `error.malformedCatalog`, `error.deviceRemoved`, `error.recreateRenderer`, `common.retry`) are **not** displayed by those IDs today — do not look for a `Retry` button or `Recreate Renderer` button in error modals.

## 11. Troubleshooting and Exact Error Messages

Error presentation paths:
- Startup or process-level failures write `TheStars Generator error (<context>): <message> [code=<n>] [field=<f>] [path=<p>] [platformCode=<code>]` (`[...]` parts only when optional values present) to stderr (`PrintError`, `Composition.cpp:203-215`), except specific smoke/check messages with their own exact strings.
- Interactive recoverable errors open the centered error modal showing `Message` + `Field` with `Cancel` dismiss button (and also record a notification; error notifications are not toasted).

| Symptom / exact message | Where shown / exit code | Cause | Action |
|---|---|---|---|
| `Usage: TheStarsGenerator [--version \| --smoke]` on stderr | CLI startup, exit `2` | Unknown argument or extra arguments passed | Run with no args, `--version`, or `--smoke` only |
| `TheStars Generator error (comInit): CoInitializeEx MTA failed [hr=...]` on stderr | Startup, exit `1` | COM apartment initialization failed on startup thread | Re-run process; ensure Windows shell/COM subsystem healthy (`Composition.cpp:994-997`) |
| `TheStars Generator error (window.Create): ...` on stderr | Startup, exit `1` | Win32 window class/HWND/D3D11 device+swapchain/ImGui init failed (`Win32Window::Create` returns `RenderInitializationFailed` with field `windowClass`, `hwnd`, `clientSize`, or stage `D3D11CreateDeviceAndSwapChain`, `GetBuffer`, `CreateRenderTargetView`, `imguiContext`, `imguiWin32`, `imguiDx11`, `imguiDx11Objects`) | Check hardware/WARP D3D11 support and GPU drivers; see `field` and `platformCode` HRESULT in stderr |
| `The bundled real-sky catalog is missing. Restore assets/catalogs/RealSky.bin or create a procedural catalog. path=<path>` (preceded by `TheStars Generator error (bundledRealSky): ...`) on stderr | Startup fallback failure, exit `1` | None of the 3 `RealSky.bin` candidates exists or loads (or session failed and fallback asset missing) | Restore `<prefix>/assets/catalogs/RealSky.bin` relative to install `bin/`, or `<exe>/assets/catalogs/RealSky.bin`, or source checkout `assets/catalogs/RealSky.bin`; pass `--name` only for Python conversion of HYG CSVs; never rename another binary format `.bin` to RealSky without validating it |
| Settings/session didn't load saved preferences | Silent fallback on next run | `settings.json` failed schema/validation (`schemaVersion != 1` or invalid field) -> defaults applied; `session.json` failed or `ActiveCatalogPath` missing/unloadable -> bundled real sky loaded (with bundled rotation if `!sessionRestored`) | Fix or remove corrupt `settings.json`/`session.json` under `%APPDATA%/TheStars/` to regenerate clean defaults on next clean exit |
| `Catalog is read-only; unlock before saving in place or use Save As.` (`field=readOnly`) | Error modal (`LastError.Message`) | In-place Save on read-only catalog (e.g. direct API or protected path) | Use **Save As...** to a different path to save a protected copy, or click **Unlock for Editing** (confirm) before saving in place to persist `ReadOnly = false` |
| `Catalog is read-only; choose a different path to save a copy.` (`field=readOnly`) | Error modal after Save As + overwrite confirm on original path | Protected catalog Save As chose original `ActiveCatalogPath_` path | Choose a **different** filename/path for a protected copy, or unlock first then save |
| `Catalog is read-only; unlock before generating.` / `Catalog is read-only; unlock before editing generation settings.` / `Catalog is read-only; unlock before loading a recipe.` (`field=readOnly`) | Error modal or disabled widgets | Generation settings, Generate, or Load Recipe gated by effective read-only (`NewProceduralDraft_` false, catalog metadata `ReadOnly` true, and not temporarily unlocked) | Click **Unlock for Editing** and confirm, or click **New** to start an unlocked procedural draft while keeping the current real sky on screen until Generate succeeds |
| `Refused to delete a protected or bundled catalog file.` (`field=catalogDelete`) | Error modal (`ViewError` via `SetExternalError`) | Delete confirmed on protected (`ReadOnly`), unsaved (empty path), or bundled `RealSky.bin` path (`Composition.cpp:1511-1516`) | Only non-protected catalogs saved to non-bundled `.bin` paths can be deleted; use Save As to save a personal copy first if needed |
| `STRC magic does not match 0x53545243` (`field=magic`), `STRC version must be 4, 5, or 6` (`field=version`, `ErrorCode::UnsupportedVersion = 4`), `Header flags exceed version mask` (`field=header.flags`), `File size is smaller than header star count requires` / `File has trailing bytes beyond header star count` (`field=file_size`), `Header hero count does not match hero-flagged records` (`field=hero_count`), `Rotation components must be within [0, 360] degrees` (`field=header.rotation`), `Direction must have unit Euclidean length within 1e-4` | Load failure modal / C++ error `Message` / stderr `[field=...]` | Corrupt, truncated, wrong-extension non-STRC file, or unsupported STRC version (`.bin` loader accepts v4/v5/v6 only; saves always v6) | Validate file with `python tools/validate_catalog.py <file.bin>` (prints `Validation failed: <path>: <field>: <reason>` and exits `1`); re-export/convert with `convert_hyg.py` or generator Save. Note v7+ files are rejected — generator does not migrate future STRC versions |
| `Duplicate origin-qualified source record ID` (`field` `stars[i].id`) | Load/save canonical validation failure | Duplicate nonzero HIP values in catalog produce identical `SourceRecordId` (`Origin`, `Value`) (`CatalogValidator.cpp:110-114`); Python validator message is `duplicate source ID <value> (origin <o>)` field `stars[i].source_id` | Fix duplicate HIP IDs or use HIP=0 with distinct ordinals so source IDs are origin-unique |
| `Catalog display name cannot form a safe filename` (`field=catalogDisplayName`) | Error modal on Export (`StartExport` precondition/coordinator returns `InvalidInput` — recorded via `RecordFailure`) | Export display name empty, all spaces/dots, sanitizes to `.`/`..`/empty, or is Windows reserved device name (`CON`, `PRN`, `AUX`, `NUL`, `COM1..9`, `LPT1..9`) | Rename/re-save catalog metadata `DisplayName` to a normal safe filename stem (procedural default `Procedural Sky` and real sky `HYG v42 Full Catalog (Real Sky)` both valid) |
| `Target file already exists and overwrite is false` (`field=overwrite`) | UI Export triggers `Overwrite existing files?` modal automatically when `Field == "overwrite"`; `TheStarsGenerate` and `convert_hyg.py` have their own CLI messages | Overwrite protection without `--overwrite` / overwrite flag | For UI export, overwrite modal asks `Overwrite existing files?` — click `Overwrite` to replace or `Cancel` to keep files. For `TheStarsGenerate`: pass `--overwrite`. For `convert_hyg.py`: pass `--overwrite` (its CLI message is `Output exists: <path>. Use --overwrite to replace it.`, exit `1`) |
| Recipe load/validation failures: `Recipe schema version is not supported.` (`field=recipe.schemaVersion`), `Recipe algorithm version is unsupported or does not match settings.` (`field=recipe.algorithmVersion`), `MaxMagnitude does not exceed MinMagnitude by hero separation.` (`field=generation.maxMagnitude`), `HeroCount exceeds Count divided by four.` (`field=generation.heroCount`), `Value is outside canonical bounds.` / `Value must be finite.` | Error modal / `TheStarsGenerate` stderr (`Recipe load failed [<field>]: ...`) | Malformed or incomplete recipe JSON, schema version != `1`, algorithm version != `1` or mismatched between root and settings, missing/extra of the 22 `generation.*` keys, non-integer ints, or cross-field rule violation | Use `assets/config/default.recipe.json` as complete template; edit only the 22 `generation.*` values within canonical bounds; enforce `maxMagnitude > minMagnitude + 1.17` and `heroCount <= count/4` |
| Render validation messages: `Render target dimensions must match prior ResizeTarget dimensions` (`field=target`), `Render target RTV must be non-null` / `Render target RTV belongs to a different D3D11 device` (`field=target.Rtv`), `Vertical FOV must be in the open interval (0, pi).` (`field=camera.verticalFovRadians`), `Camera basis must be orthonormal.` (`field=camera.basis`), `Value is outside canonical bounds.` | C++ `Result` failure (`InvalidInput`/`InvalidSettings`); in generator invalid render settings also show red `Invalid settings: ...` line in Rendering section | `Render` RTV size/geometry mismatch with prior `ResizeTarget`, RTV from another device, camera FOV outside `(0, pi)` radians or non-orthonormal basis, or settings outside API bounds (e.g. `BloomThreshold > 0.1` linear passed directly in C++) | Call `ResizeTarget(w, h)` with same dimensions as `RenderTarget` on same device; keep `Camera` orthonormal with radians FOV in `(0, pi)`; keep `BloomThreshold` linear in `[0, 0.1]` (UI slider already maps `0..10` display to `0..0.1` linear) |
| `D3D11 renderer is in device-removed state; caller must recreate it` (`Code = DeviceRemoved = 13`, field `device`) or other removal error `Message` (e.g. `D3D11 constant buffer Map failed` with `Code = DeviceRemoved`) | Error modal in generator / `Result` `Error` for C++ consumers | GPU device removed/reset/HUNG (or internal simulated removal test) latches renderer `DeviceLost` | In **generator**: dismiss modal; close generator cleanly and relaunch (renderer instance latches until destroyed; generator has no automatic in-process renderer recreation button — `error.recreateRenderer` string is reserved). In **C++ consumer code**: destroy the latched `D3D11Renderer`, recreate device/context if device removal persists, call `D3D11Renderer::Create`, then `ResizeTarget` and `SetCatalog` again (`INTEGRATION.md` §7.4). Non-removal `E_FAIL` errors do not latch removal. |
| Folder dialog opens behind window or disappears (historical issue — fixed before C40) | Dialog behavior | Current `Win32FileDialog` always passes `hwndOwner` (`Owner_`) and `BIF_RETURNONLYFSDIRS` with `CoTaskMemFree(pidl)` cleanup | Keep single instance interaction; press `Esc`/`Cancel` in dialog if dismissed — Cancel leaves prior folder and no error modal |

## 12. Data and Code Licensing Reminders for Generator Users

- Bundled default `RealSky.bin` (`HYG v42 Full Catalog (Real Sky)`, 109,400 stars, read-only) is HYG-derived only and under **CC BY-SA 4.0** — attribution to Astronexus / HYG Database and share-alike apply to redistributed HYG-derived catalogs. It has **no Tycho-2 NonCommercial restriction**.
- If you load, save copies of, or export recipes derived from **expanded HYG + Tycho-2** catalogs (`hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`, or CSVs converted from them), those expanded datasets contain Tycho-2 under **CC BY-NC 3.0 IGO** with the **NonCommercial restriction** — combined files are **not CC BY-SA-only** (HYG rows remain CC BY-SA 4.0). Note also that generator **Save / Save As** of an expanded catalog writes a `.bin` containing those same star positions/records (metadata `Origin` on save follows `StrcWriter`: expanded catalogs have `Origin == CatalogOrigin::Hyg` so their copies have `IsProcedural` flag clear and keep the same underlying HYG + Tycho-2 data license even though header `displayName`/rotation may change — data license obligations attach to the data, not the filename!). Keep attribution and `DATA_LICENSE.txt` / `THIRD_PARTY_NOTICES.md` with distributed copies.
- Remember STRC save from a loaded real-sky catalog writes `IsProcedural` flag based on `metadata.Origin == Procedural`: real-sky/expanded catalogs load with `Origin = Hyg`, so their saved copies correctly remain non-procedural HYG-derived data.
- Both `cmake --install` and the official binary ZIP `TheStarsGenerator-0.1.0-win-x64.zip` deliberately package **all** of `assets/` (including expanded NonCommercial files and `.csv.gz`) into `<prefix>/assets/` with a prominent NonCommercial banner in root `README.md` — if you distribute an install tree or the package, comply with both licenses and retain `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, `assets/data/hyg_v42_tycho2_NOTICE.txt`, and `assets/data/Tycho2_ReadMe.txt`. Code is MIT (`../LICENSE`); bundled PNG screenshots in `docs/images/` depict the generator with bundled real sky (do not strip data notices when redistributing the catalog data they depict). Full links and URLs in [CATALOGS.md](CATALOGS.md#6-data-licensing-and-attribution-distinct-terms), [DATA_LICENSE.txt](../DATA_LICENSE.txt), and [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).
