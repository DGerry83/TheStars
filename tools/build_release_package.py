#!/usr/bin/env python3
"""Deterministic local release ZIP builder for TheStars (stdlib only)."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import tempfile
import zipfile

VERSION = "0.1.0"
BINARY_ZIP_NAME = f"TheStarsGenerator-{VERSION}-win-x64.zip"
SOURCE_ZIP_NAME = f"TheStars-{VERSION}-source.zip"
BINARY_ROOT = f"TheStarsGenerator-{VERSION}-win-x64"
SOURCE_ROOT = f"TheStars-{VERSION}-source"
FIXED_DATE_TIME = (2026, 12, 25, 0, 0, 0)
IMGUI_PIN = "1ddd7ee13d12cf2663ca175141e38398fab39711"
JSON_PIN = "55f93686c01528224f448c19128836e7df245f72"

DOC_FILES = [
    "docs/INTEGRATION.md",
    "docs/GENERATOR.md",
    "docs/CATALOGS.md",
    "docs/PERFORMANCE.md",
    "docs/VALIDATION.md",
]
DOC_IMAGES = [
    "docs/images/starfield-view.png",
    "docs/images/performance-view.png",
    "docs/images/export-view.png",
]
EXAMPLE_FILES = [
    "examples/MinimalD3D11/README.md",
    "examples/MinimalD3D11/CMakeLists.txt",
    "examples/MinimalD3D11/main.cpp",
]
ROOT_PACKAGE_FILES = [
    "README.md",
    "LICENSE",
    "DATA_LICENSE.txt",
    "THIRD_PARTY_NOTICES.md",
    "CHANGELOG.md",
]
REQUIRED_BINARY_FILES = [
    "bin/TheStarsGenerator.exe",
    "bin/TheStarsGenerate.exe",
    "bin/TheStarsBenchmark.exe",
    "lib/TheStarsCore.lib",
    "lib/TheStarsApplication.lib",
    "lib/TheStarsD3D11.lib",
    "lib/cmake/TheStars/TheStarsConfig.cmake",
    "lib/cmake/TheStars/TheStarsConfigVersion.cmake",
    "lib/cmake/TheStars/TheStarsTargets.cmake",
    "assets/catalogs/RealSky.bin",
    "assets/catalogs/hyg_v42_tycho2_250k.bin",
    "assets/catalogs/hyg_v42_tycho2_400k.bin",
    "assets/data/hyg_v42_tycho2_400k.csv.gz",
    "assets/data/hyg_v42_tycho2_NOTICE.txt",
    "assets/data/Tycho2_ReadMe.txt",
    *DOC_FILES,
    *DOC_IMAGES,
    *EXAMPLE_FILES,
    *ROOT_PACKAGE_FILES,
]

FORBIDDEN_BINARY_SEGMENTS = {
    ".git", ".flybywire", ".vs", ".vscode", "__pycache__", "CMakeFiles",
    "tests", "plans",
}
FORBIDDEN_SOURCE_SEGMENTS = {
    ".git", ".vs", ".vscode", "__pycache__", "CMakeFiles",
}
FORBIDDEN_NAMES = {
    "CMakeCache.txt", "IMPEDIMENTS.md", "GATES.md", "PROGRESS_LOG.md",
    "CHUNK_MAP.md", ".gitkeep", "preview.bmp",
}
FORBIDDEN_SUFFIXES = {".pyc", ".obj", ".pdb", ".ilk", ".exp", ".tlog", ".tmp"}


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def find_forbidden(rel_posix: str, is_binary: bool) -> list[str]:
    pure = PurePosixPath(rel_posix)
    reasons: list[str] = []
    segments = set(pure.parts[:-1]) | set(pure.parts)
    bad_segments = FORBIDDEN_BINARY_SEGMENTS if is_binary else FORBIDDEN_SOURCE_SEGMENTS
    for seg in sorted(segments & bad_segments):
        reasons.append(f"segment:{seg}")
    if is_binary:
        for seg in ("active", "knowledge"):
            if seg in pure.parts:
                reasons.append(f"segment:{seg}")
    if is_binary and pure.name in FORBIDDEN_NAMES:
        reasons.append(f"name:{pure.name}")
    if is_binary and pure.name.startswith("CHUNK_C") and pure.name.endswith("_CONTRACT.md"):
        reasons.append(f"contract:{pure.name}")
    if pure.suffix.lower() in FORBIDDEN_SUFFIXES:
        reasons.append(f"suffix:{pure.suffix.lower()}")
    if is_binary and pure.name == "build_release_package.py":
        reasons.append("release-builder-script-in-binary")
    if not is_binary and rel_posix.startswith(".flybywire/") and not rel_posix.startswith(".flybywire/finished/"):
        reasons.append("non-finished-flybywire-entry")
    if rel_posix.startswith("build/") or "/build/" in rel_posix:
        reasons.append("build-dir-entry")
    return reasons


def write_deterministic_zip(zip_path: Path, entries: dict[str, Path]) -> str:
    zip_path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for arcname in sorted(entries):
            data = entries[arcname].read_bytes()
            zi = zipfile.ZipInfo(filename=arcname, date_time=FIXED_DATE_TIME)
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.create_system = 0
            zi.external_attr = 0o100644 << 16
            zf.writestr(zi, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    return sha256_file(zip_path)


def write_sha256_sidecar(zip_path: Path, digest: str) -> Path:
    sidecar = zip_path.with_name(zip_path.name + ".sha256")
    sidecar.write_text(f"{digest}  {zip_path.name}\n", encoding="utf-8", newline="\n")
    return sidecar


def check_source_pins(repo_root: Path) -> dict[str, object]:
    deps_text = (repo_root / "cmake" / "dependencies.cmake").read_text(encoding="utf-8")
    notices_text = (repo_root / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
    for pin in (IMGUI_PIN, JSON_PIN):
        if pin not in deps_text or pin not in notices_text:
            raise RuntimeError(f"Pinned commit {pin} missing from dependencies.cmake or THIRD_PARTY_NOTICES.md")
    git_heads: dict[str, str] = {}
    deps_dir = repo_root / "build" / "windows-msvc" / "_deps"
    for sub in ("imgui-src", "nlohmann_json-src"):
        repo = deps_dir / sub
        if (repo / ".git").exists() or (repo / "HEAD").exists():
            proc = subprocess.run(
                ["git", "-C", str(repo), "rev-parse", "HEAD"],
                capture_output=True, text=True, check=False,
            )
            if proc.returncode == 0:
                git_heads[sub] = proc.stdout.strip()
    if git_heads.get("imgui-src", IMGUI_PIN) != IMGUI_PIN:
        raise RuntimeError(f"Local imgui checkout HEAD mismatch: {git_heads}")
    if git_heads.get("nlohmann_json-src", JSON_PIN) != JSON_PIN:
        raise RuntimeError(f"Local nlohmann_json checkout HEAD mismatch: {git_heads}")
    return {"imgui": IMGUI_PIN, "nlohmann_json": JSON_PIN, "localCheckoutHeads": git_heads}


def build_binary_zip(repo_root: Path, build_dir: Path, cmake_exe: str, out_dir: Path) -> dict[str, object]:
    staging_base = Path(tempfile.mkdtemp(prefix="thestars_c41_stage_", dir=str(repo_root / "build")))
    try:
        prefix = staging_base / "prefix"
        proc = subprocess.run(
            [cmake_exe, "--install", str(build_dir), "--config", "Release", "--prefix", str(prefix)],
            capture_output=True, text=True, check=False,
        )
        if proc.returncode != 0:
            raise RuntimeError(f"cmake --install failed ({proc.returncode}):\n{proc.stdout}\n{proc.stderr}")

        staged_files = sorted(p for p in prefix.rglob("*") if p.is_file())
        rel_files = [p.relative_to(prefix).as_posix() for p in staged_files]
        missing = [rel for rel in REQUIRED_BINARY_FILES if not (prefix / rel).is_file()]
        if missing:
            raise RuntimeError(f"Missing required staged package files: {missing}")
        header_count = sum(1 for r in rel_files if r.startswith("include/") and r.endswith(".h"))
        if header_count != 21:
            raise RuntimeError(f"Expected 21 public headers, staged {header_count}")
        targets_text = (prefix / "lib" / "cmake" / "TheStars" / "TheStarsTargets.cmake").read_text(encoding="utf-8")
        if "TheStars::Infrastructure" in targets_text:
            raise RuntimeError("TheStars::Infrastructure unexpectedly exported in TheStarsTargets.cmake")

        if (prefix / "README.md").read_bytes() != (repo_root / "cmake" / "PackageREADME.md").read_bytes():
            raise RuntimeError("Staged README.md is not cmake/PackageREADME.md")

        source_assets = sorted(
            p.relative_to(repo_root / "assets").as_posix()
            for p in (repo_root / "assets").rglob("*")
            if p.is_file() and p.name != ".gitkeep"
        )
        staged_assets = sorted(r[len("assets/"):] for r in rel_files if r.startswith("assets/"))
        if source_assets != staged_assets:
            raise RuntimeError("Staged assets file list differs from source assets list")
        asset_sha_mismatches = [
            rel for rel in staged_assets
            if sha256_file(prefix / "assets" / rel) != sha256_file(repo_root / "assets" / rel)
        ]
        if asset_sha_mismatches:
            raise RuntimeError(f"Asset byte mismatches after install: {asset_sha_mismatches[:5]}")

        forbidden = []
        for rel in rel_files:
            reasons = find_forbidden(rel, is_binary=True)
            if reasons:
                forbidden.append({"path": rel, "reasons": reasons})
        if forbidden:
            raise RuntimeError(f"Forbidden staged files found: {forbidden[:10]}")

        entries = {f"{BINARY_ROOT}/{rel}": prefix / rel for rel in rel_files}
        zip_path = out_dir / BINARY_ZIP_NAME
        digest = write_deterministic_zip(zip_path, entries)
        sidecar = write_sha256_sidecar(zip_path, digest)
        return {
            "zipPath": str(zip_path),
            "sha256Path": str(sidecar),
            "sha256": digest,
            "sizeBytes": zip_path.stat().st_size,
            "memberCount": len(entries),
            "headerCount": header_count,
            "assetFileCount": len(staged_assets),
            "nonCommercialAssetsIncluded": True,
            "assetByteMismatches": 0,
            "forbiddenCount": 0,
        }
    finally:
        shutil.rmtree(staging_base, ignore_errors=True)


def build_source_zip(repo_root: Path, out_dir: Path) -> dict[str, object]:
    proc = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
        cwd=str(repo_root), capture_output=True, check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"git ls-files failed: {proc.stderr.decode('utf-8', errors='replace')}")
    raw_paths = [p.decode("utf-8") for p in proc.stdout.split(b"\x00") if p]
    selected: dict[str, Path] = {}
    excluded_flybywire = 0
    for rel in sorted(set(raw_paths)):
        rel_posix = rel.replace("\\", "/")
        if rel_posix.startswith(".flybywire/") and not rel_posix.startswith(".flybywire/finished/"):
            excluded_flybywire += 1
            continue
        p = repo_root / rel_posix
        if not p.is_file() or p.is_symlink():
            continue
        reasons = find_forbidden(rel_posix, is_binary=False)
        if reasons:
            raise RuntimeError(f"Source candidate {rel_posix} failed hygiene precheck: {reasons}")
        selected[f"{SOURCE_ROOT}/{rel_posix}"] = p

    forbidden_members = []
    for arc in sorted(selected):
        rel = arc[len(SOURCE_ROOT) + 1:]
        reasons = find_forbidden(rel, is_binary=False)
        if reasons:
            forbidden_members.append({"path": arc, "reasons": reasons})
    if forbidden_members:
        raise RuntimeError(f"Forbidden source members: {forbidden_members[:10]}")

    zip_path = out_dir / SOURCE_ZIP_NAME
    digest = write_deterministic_zip(zip_path, selected)
    sidecar = write_sha256_sidecar(zip_path, digest)
    return {
        "zipPath": str(zip_path),
        "sha256Path": str(sidecar),
        "sha256": digest,
        "sizeBytes": zip_path.stat().st_size,
        "memberCount": len(selected),
        "excludedNonFinishedFlybywireCount": excluded_flybywire,
        "activeFlybywireMembers": 0,
    }


def main() -> int:
    default_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description="Build deterministic TheStars release ZIPs locally.")
    parser.add_argument("--repo-root", default=str(default_root))
    parser.add_argument("--build-dir", default=None, help="Release CMake build tree for cmake --install.")
    parser.add_argument("--cmake", default="cmake", help="Path to cmake executable.")
    parser.add_argument("--out-dir", default=None, help="Output directory (default <repo>/build/release).")
    parser.add_argument("--source-only", action="store_true")
    parser.add_argument("--binary-only", action="store_true")
    args = parser.parse_args()

    repo_root = Path(args.repo_root).resolve()
    out_dir = Path(args.out_dir).resolve() if args.out_dir else (repo_root / "build" / "release")
    out_dir.mkdir(parents=True, exist_ok=True)

    pins = check_source_pins(repo_root)
    result: dict[str, object] = {"repoRoot": str(repo_root), "outDir": str(out_dir), "pins": pins}
    if not args.source_only:
        if not args.build_dir:
            raise SystemExit("--build-dir is required for the binary package")
        result["binary"] = build_binary_zip(repo_root, Path(args.build_dir).resolve(), args.cmake, out_dir)
    if not args.binary_only:
        result["source"] = build_source_zip(repo_root, out_dir)
    sys.stdout.reconfigure(encoding="utf-8")
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
