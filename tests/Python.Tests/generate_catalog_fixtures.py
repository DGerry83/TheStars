#!/usr/bin/env python3
"""Deterministic checked generator for STRC v4/v5/v6 golden fixtures.

Run from the repository root:
    python tests/Python.Tests/generate_catalog_fixtures.py
    python tests/Python.Tests/generate_catalog_fixtures.py --check
"""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import sys

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DIR = REPO_ROOT / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from thestars.catalog_format import (  # noqa: E402
    EXPORT_VERSION,
    HEADER_FLAG_HAS_CUSTOM_NAME,
    HEADER_FLAG_READ_ONLY,
    HEADER_SIZE,
    RECORD_SIZE,
    SUPPORTED_VERSIONS,
    CatalogOrigin,
    SourceRecordId,
    SpectralType,
    StarFlags,
    StarRecord,
    StrcCatalog,
    StrcHeader,
    _encode_version,
    decode,
    encode,
)

FIXED_TIMESTAMP = "2026-12-24T00:00:00Z"
FIXTURE_SEED = 42
FIXTURE_FLAGS = HEADER_FLAG_READ_ONLY | HEADER_FLAG_HAS_CUSTOM_NAME
FIXTURE_ROTATION_V5_V6 = (10.0, 20.0, 30.0)
FIXTURE_DISPLAY_NAMES = {
    4: "Minimal V4",
    5: "Minimal V5",
    6: "Minimal V6",
}
FIXTURE_FILENAMES = {
    4: "minimal_v4.bin",
    5: "minimal_v5.bin",
    6: "minimal_v6.bin",
}
DEFAULT_OUTPUT_DIR = REPO_ROOT / "tests" / "data"


def fixture_stars() -> tuple[StarRecord, StarRecord, StarRecord]:
    origin = CatalogOrigin.Hyg
    return (
        StarRecord(
            source_id=SourceRecordId.from_legacy(origin, 10001, 0),
            distance_pc=10.0,
            spectral_type=int(SpectralType.B),
            flags=int(StarFlags.Hero),
            direction=(1.0, 0.0, 0.0),
            apparent_magnitude=1.25,
            color=(1.0, 0.5, 0.25),
            temperature_k=10000.0,
        ),
        StarRecord(
            source_id=SourceRecordId.from_legacy(origin, 0, 1),
            distance_pc=None,
            spectral_type=int(SpectralType.A),
            flags=int(StarFlags.None_),
            direction=(0.0, 1.0, 0.0),
            apparent_magnitude=2.5,
            color=(0.25, 0.5, 1.0),
            temperature_k=7500.0,
        ),
        StarRecord(
            source_id=SourceRecordId.from_legacy(origin, 20002, 2),
            distance_pc=25.0,
            spectral_type=int(SpectralType.Unknown),
            flags=int(StarFlags.None_),
            direction=(0.0, 0.0, 1.0),
            apparent_magnitude=-0.75,
            color=(1.0, 1.0, 1.0),
            temperature_k=3200.0,
        ),
    )


def fixture_catalog(version: int) -> StrcCatalog:
    if version not in SUPPORTED_VERSIONS:
        raise ValueError(f"unsupported fixture version: {version}")
    rotation = (0.0, 0.0, 0.0) if version == 4 else FIXTURE_ROTATION_V5_V6
    header = StrcHeader(
        version=version,
        flags=FIXTURE_FLAGS,
        generation_seed=FIXTURE_SEED,
        gen_params=(0.0,) * 8,
        rotation=rotation,
        display_name=FIXTURE_DISPLAY_NAMES[version],
        date=FIXED_TIMESTAMP,
    )
    return StrcCatalog(header=header, stars=fixture_stars())


def build_fixture_bytes(version: int) -> bytes:
    catalog = fixture_catalog(version)
    data = encode(catalog) if version == EXPORT_VERSION else _encode_version(catalog, version)
    decoded = decode(data)
    if decoded.header.version != version:
        raise RuntimeError(f"fixture self-check version mismatch for v{version}")
    if decoded.stars != catalog.stars:
        raise RuntimeError(f"fixture self-check star round-trip mismatch for v{version}")
    expected_size = HEADER_SIZE + RECORD_SIZE * len(catalog.stars)
    if len(data) != expected_size:
        raise RuntimeError(f"fixture self-check size mismatch: {len(data)} != {expected_size}")
    return data


def generate_fixtures(output_dir: Path = DEFAULT_OUTPUT_DIR) -> list[Path]:
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    written: list[Path] = []
    for version in SUPPORTED_VERSIONS:
        data = build_fixture_bytes(version)
        path = output_dir / FIXTURE_FILENAMES[version]
        path.write_bytes(data)
        if path.read_bytes() != data:
            raise RuntimeError(f"fixture read-back mismatch: {path}")
        written.append(path)
    return written


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT_DIR)
    parser.add_argument("--check", action="store_true", help="verify existing files without writing")
    args = parser.parse_args(argv)

    mismatches = 0
    for version in SUPPORTED_VERSIONS:
        expected = build_fixture_bytes(version)
        path = args.output_dir / FIXTURE_FILENAMES[version]
        if args.check:
            actual = path.read_bytes() if path.exists() else None
            status = "OK" if actual == expected else "MISMATCH"
            if actual != expected:
                mismatches += 1
        else:
            args.output_dir.mkdir(parents=True, exist_ok=True)
            path.write_bytes(expected)
            actual = path.read_bytes()
            status = "WRITTEN" if actual == expected else "MISMATCH"
            if actual != expected:
                mismatches += 1
        digest = hashlib.sha256(expected).hexdigest()
        print(f"{path} size={len(expected)} version={version} sha256={digest} status={status}")
    return 1 if mismatches else 0


if __name__ == "__main__":
    raise SystemExit(main())
