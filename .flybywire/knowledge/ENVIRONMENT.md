# Environment Cache

## Project

- **Project root**: `C:\Users\Matt\source\repos\TheStars`
- **Detected**: 2026-12-24
- **Host OS**: Windows
- **Workspace access**: Root is readable/writable and contains the verified project skeleton.

## Shell

- **Command-tool shell**: Git Bash (`/usr/bin/bash`), GNU bash 5.2.37 (x86_64-pc-msys)
- **Working-directory form in Bash**: `/c/Users/Matt/source/repos/TheStars`
- **Native chaining operator**: `&&` (also `;`)
- **Verification probe**: `pwd && git status --short --branch`
- **Path rule**: Use Unix shell syntax and forward slashes in Bash commands. Use the dedicated file tools for file operations.

## Tools

- **Git**: 2.51.2.windows.1
- **GitHub CLI**: `gh` is on `PATH`; authenticated as `DGerry83` with HTTPS operations.
- **Python**: 3.14.0 at `C:\Users\Matt\AppData\Local\Programs\Python\Python314\python.exe`
- **MSVC**: Visual Studio 18 CMake uses MSVC 19.51.36248.0 / toolset 14.51.36231. `cl.exe` 14.44.35207 is separately on `PATH`; rely on CMake's selected toolchain for project builds.
- **Shader compilers**: `fxc.exe` and `dxc.exe` are on `PATH` from Windows SDK 10.0.26100.0.
- **CMake**: 4.3.1-msvc1 at `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`; not on `PATH`.
- **.NET**: `dotnet` is on `PATH`.

## Build and Test Commands

Run from the project root in Git Bash:

```bash
CMAKE="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
CTEST="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe"
"$CMAKE" --preset windows-msvc
"$CMAKE" --build --preset windows-msvc-debug
"$CTEST" --preset windows-msvc-debug
```

- Release build: `"$CMAKE" --build --preset windows-msvc-release`
- Release tests: `"$CTEST" --preset windows-msvc-release`
- Bootstrap runtime scenario: `./build/windows-msvc/Debug/TheStarsGenerator.exe --version`
- Expected output: `TheStars Generator 0.1.0`

## Machine Quirks

- `gh` is available at `C:\Program Files\GitHub CLI\gh.exe`.
- The source Cinematic Shaders shader batch file searches older SDK paths and can miss the installed `D:` SDK even though `fxc.exe` is on `PATH`; new tooling should use compiler discovery rather than copy that fixed list.
- Windows SDK root is `D:\Windows Kits\10` (SDK `10.0.26100.0` headers/libs under `D:\Windows Kits\10\Include` and `...\Lib`), not `C:\Program Files (x86)\Windows Kits\...`.
- `fxc.exe` (`10.0.26100.0`) supports `/WX` (warnings as errors) but rejects `/W0`-`/W4` and `/Wall` with `Unknown or invalid option`. In Git Bash, `/...` compiler flags are MSYS path-converted to `C:/Program Files/Git/...` — use `-` flags (`-WX`, `-T`, `-E`) or `MSYS2_ARG_CONV_EXCL='*'` in manual Bash runs.
