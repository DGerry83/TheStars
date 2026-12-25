# Chunk Contract: Generator Strings and Visual Style

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C31
## Advances Milestone: M9

### Scope

- Centralize every approved Section 7 UI string ID and English text for the generator.
- Implement the exact Section 6 palette, typography, control geometry, spacing, rounding, borders, focus, and 100/125/150/200% scaling policy in `ImGuiStyle`.
- Apply the style to the existing shell and add string/style contract tests. Do not add the actual settings view or presenter.

### Inputs (must exist before starting)

- C29 is committed in `4ad1c6a`; ImGui shell is available.
- Approved design Sections 6 and 7 contain the exact inventory.
- Root CMake auto-discovers generator infrastructure sources while excluding the ImGui DX11 backend.

### Outputs (must be created/changed)

- `src/Infrastructure/Generator/UiStrings.h`
- `src/Infrastructure/Generator/UiStrings.cpp` if needed for centralized values.
- `src/Infrastructure/Generator/ImGuiStyle.h/.cpp`
- `tests/Infrastructure.Tests/UiContractTests.cpp` and minimal test CMake support.
- C31 integration update to `Win32Window.cpp` or `Composition.cpp` only where needed to apply style.

### Constraints

- Every Section 7 UI string is defined exactly once under its stable ID, with no enable/disable starfield option. CLI messages remain in their existing tool modules.
- Use exact palette hex values, Segoe UI 16 px, 28 px controls, 8 px base spacing, 4 px rounding, 1 px borders, opaque panels, and visible keyboard focus.
- UI scale options are 100/125/150/200%, with per-monitor DPI handling and no process-global DPI state changes.
- No custom icon font, decorative glow, audio, or external UI assets. ImGui stays confined to generator targets.
- No global mutable strings/style state; style application is explicit and scoped.
- Do not commit or push; the implementation lead reviews, commits, and pushes.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Tests enumerate the approved string table, detect duplicates/missing IDs/text mismatches, and verify style/scaling values.
- Real shell smoke applies style at all four scales without resource leaks or output/resize regressions.
- Run version scenarios, install/package checks, and dependency/native audits.
- Clean temporary outputs/caches and preserve existing images.

### Rollback

- Revert C31 string/style/test and shell-integration changes.
