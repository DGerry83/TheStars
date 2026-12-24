# Environment Cache

## Project

- **Project root**: `C:\Users\Matt\source\repos\TheStars`
- **Detected**: 2026-12-24
- **Host OS**: Windows
- **Workspace access**: Root exists, is initially empty, and is writable.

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
- **MSVC**: `cl.exe` 14.44.35207 is on `PATH` under Visual Studio 18 Community.
- **Shader compilers**: `fxc.exe` and `dxc.exe` are on `PATH` from Windows SDK 10.0.26100.0.
- **CMake**: 4.3.1-msvc1 at `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`; not on `PATH`.
- **.NET**: `dotnet` is on `PATH`.

## Build and Test Commands

Not yet defined. Project bootstrap must establish CMake presets and build/test commands using the tools above.

## Machine Quirks

- `gh` is available at `C:\Program Files\GitHub CLI\gh.exe`.
- FlyByWire v3 references `reference/templates/ENVIRONMENT.md`, but this v3 installation contains no `reference/` tree. This cache was completed directly from the required fields in `CORE_PROTOCOLS.md` §4.2.
- The source Cinematic Shaders shader batch file searches older SDK paths and can miss the installed `D:` SDK even though `fxc.exe` is on `PATH`; new tooling should use compiler discovery rather than copy that fixed list.
