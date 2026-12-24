#!/usr/bin/env python3
"""Build nested HYG + Tycho-2 250k/400k catalogs through the C12 converter."""

from __future__ import annotations

import argparse
import csv
import gzip
import io
import itertools
import os
from pathlib import Path
import sys
import tempfile

_TOOLS_DIR = Path(__file__).resolve().parent
if str(_TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(_TOOLS_DIR))

from convert_hyg import ConversionError, convert_hyg_catalog  # noqa: E402
from thestars.hyg_csv import REQUIRED_COLUMNS  # noqa: E402
from thestars.reports import (  # noqa: E402
    ConversionReport,
    format_conversion_report,
    format_output_exists,
)

SIZE_SPECS = (
    (250000, "hyg_v42_tycho2_250k.bin", "HYG v42 + Tycho-2 Brightest 250k"),
    (400000, "hyg_v42_tycho2_400k.bin", "HYG v42 + Tycho-2 Brightest 400k"),
)
ROTATION = (0.0, 0.0, 0.0)
DATE = "2026-12-24T00:00:00Z"


def gzip_compress_deterministic(data: bytes) -> bytes:
    buffer = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buffer, compresslevel=9, mtime=0) as stream:
        stream.write(data)
    return buffer.getvalue()


def _write_bytes_atomic(output_path: Path, data: bytes, overwrite: bool) -> None:
    parent_dir = output_path.parent
    try:
        fd, tmp_name = tempfile.mkstemp(
            dir=str(parent_dir),
            prefix=f".{output_path.name}.",
            suffix=".tmp",
        )
    except OSError as exc:
        raise ConversionError(
            "write_failed",
            f"Failed to create temporary output in {parent_dir}: {exc}",
            path=output_path,
        ) from exc

    tmp_path = Path(tmp_name)
    committed = False
    try:
        with os.fdopen(fd, "wb") as handle:
            fd = -1
            written = handle.write(data)
            if written != len(data):
                raise OSError(f"short write: {written} of {len(data)} bytes")
            handle.flush()
            os.fsync(handle.fileno())
        if not overwrite and output_path.exists():
            raise ConversionError(
                "output_exists",
                format_output_exists(output_path),
                path=output_path,
                field="overwrite",
            )
        os.replace(tmp_path, output_path)
        committed = True
    except ConversionError:
        raise
    except OSError as exc:
        raise ConversionError(
            "write_failed",
            f"Failed to write output file {output_path}: {exc}",
            path=output_path,
        ) from exc
    finally:
        if fd != -1:
            try:
                os.close(fd)
            except OSError:
                pass
        if not committed:
            try:
                tmp_path.unlink(missing_ok=True)
            except OSError:
                pass


def package_expanded_gzip(
    input_csv: str | Path,
    output_gz: str | Path,
    overwrite: bool = False,
) -> int:
    src = Path(input_csv)
    dst = Path(output_gz)
    if dst.parent and not dst.parent.is_dir():
        raise ConversionError(
            "missing_parent",
            f"Output parent directory does not exist: {dst.parent}",
            path=dst,
        )
    if not overwrite and dst.exists():
        raise ConversionError(
            "output_exists",
            format_output_exists(dst),
            path=dst,
            field="overwrite",
        )
    try:
        raw = src.read_bytes()
    except OSError as exc:
        raise ConversionError(
            "input_read_failed",
            f"Failed to read input CSV {src}: {exc.strerror or str(exc)}",
            path=src,
        ) from exc

    compressed = gzip_compress_deterministic(raw)
    if gzip.decompress(compressed) != raw:
        raise ConversionError("gzip_round_trip_failed", "Deterministic gzip round-trip mismatch")
    _write_bytes_atomic(dst, compressed, overwrite)
    return len(compressed)


def _open_input_text(path: Path):
    if str(path).lower().endswith(".csv.gz"):
        return gzip.open(path, mode="rt", encoding="utf-8", newline="")
    return open(path, "r", encoding="utf-8", newline="")


def _write_slice_csv(path: Path, header: list[str], rows: list[list[str]]) -> None:
    with open(path, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, lineterminator="\n")
        writer.writerow(header)
        writer.writerows(rows)


def build_expanded_sky(
    input_path: str | Path,
    output_dir: str | Path,
    limit: int = 0,
    overwrite: bool = False,
) -> tuple[ConversionReport, ...]:
    if isinstance(limit, bool) or not isinstance(limit, int) or limit < 0:
        raise ConversionError(
            "invalid_limit",
            f"Invalid limit {limit!r}: limit must be a non-negative integer",
        )
    if input_path is None or str(input_path) == "":
        raise ConversionError("invalid_input_path", "Input path must not be empty")
    if output_dir is None or str(output_dir) == "":
        raise ConversionError("invalid_output_path", "Output directory must not be empty")

    src = Path(input_path)
    out_dir = Path(output_dir)
    if not src.is_file():
        raise ConversionError(
            "input_not_found",
            f"Input CSV file does not exist: {src}",
            path=src,
        )

    targets = [(out_dir / fname, display_name) for _, fname, display_name in SIZE_SPECS]
    if not overwrite:
        existing = [path for path, _ in targets if path.exists()]
        if existing:
            raise ConversionError(
                "output_exists",
                format_output_exists(existing[0]),
                path=existing[0],
                field="overwrite",
            )

    max_target = SIZE_SPECS[-1][0]
    max_pool = min(max_target, limit) if limit > 0 else max_target

    try:
        with _open_input_text(src) as handle:
            reader = csv.reader(handle)
            header = next(reader, None)
            if not header or any(col not in header for col in REQUIRED_COLUMNS):
                raise ConversionError(
                    "missing_columns",
                    f"Input CSV is missing required HYG columns: {src}",
                    path=src,
                )
            buffered = list(itertools.islice((row for row in reader if row), max_pool + 1))
    except ConversionError:
        raise
    except (OSError, EOFError, UnicodeDecodeError, csv.Error) as exc:
        raise ConversionError(
            "input_read_failed",
            f"Failed to read expanded CSV {src}: {exc}",
            path=src,
        ) from exc

    has_more_rows = len(buffered) > max_pool
    pool_rows = [
        (row + [""] * len(header))[: len(header)] for row in buffered[:max_pool]
    ]

    reports: list[ConversionReport] = []
    out_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp_dir:
        tmp_dir_path = Path(tmp_dir)
        for (target_size, _, display_name), (out_path, _) in zip(SIZE_SPECS, targets):
            slice_rows = pool_rows[:target_size]
            covers_whole_input = (
                limit == 0 and not has_more_rows and len(slice_rows) == len(pool_rows)
            )
            if covers_whole_input:
                slice_input: Path = src
            else:
                slice_input = tmp_dir_path / f"slice_{len(slice_rows)}.csv"
                _write_slice_csv(slice_input, header, slice_rows)

            report = convert_hyg_catalog(
                input_path=slice_input,
                output_path=out_path,
                display_name=display_name,
                limit=0,
                strict=False,
                overwrite=overwrite,
                rotation=ROTATION,
                date=DATE,
            )
            reports.append(report)

    return tuple(reports)


def _limit_type(value: str) -> int:
    try:
        parsed = int(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(f"invalid limit {value!r}") from exc
    if parsed < 0:
        raise argparse.ArgumentTypeError(f"limit must be non-negative, got {parsed}")
    return parsed


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Build nested 250k and 400k HYG + Tycho-2 STRC catalogs through the checked converter.",
        formatter_class=lambda prog: argparse.HelpFormatter(prog, max_help_position=30, width=120),
    )
    parser.add_argument("-i", "--input", required=True, help="Input expanded HYG v42 + Tycho-2 CSV or .csv.gz path.")
    parser.add_argument(
        "-o",
        "--output-dir",
        "--output",
        dest="output_dir",
        required=True,
        help="Output directory for expanded binary catalogs.",
    )
    parser.add_argument("--limit", type=_limit_type, default=0, help="Optional input data-row pool limit; 0 uses all rows up to target sizes.")
    parser.add_argument("--overwrite", action="store_true", help="Replace existing expanded output files.")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        reports = build_expanded_sky(
            input_path=args.input,
            output_dir=args.output_dir,
            limit=args.limit,
            overwrite=args.overwrite,
        )
    except ConversionError as exc:
        print(exc.message, file=sys.stderr)
        return 1

    print("\n".join(format_conversion_report(report) for report in reports))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
