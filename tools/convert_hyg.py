#!/usr/bin/env python3
"""Convert an explicit HYG CSV file to a checked STRC v6 catalog."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import sys
import tempfile

_TOOLS_DIR = Path(__file__).resolve().parent
if str(_TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(_TOOLS_DIR))

from thestars.catalog_format import (  # noqa: E402
    EXPORT_VERSION,
    HEADER_FLAG_HAS_CUSTOM_NAME,
    HEADER_FLAG_READ_ONLY,
    StrcCatalog,
    StrcFormatError,
    StrcHeader,
    encode,
)
from thestars.hyg_csv import HygCsvError, transform_hyg_csv  # noqa: E402
from thestars.reports import (  # noqa: E402
    ConversionReport,
    format_conversion_report,
    format_csv_empty,
    format_csv_row_error,
    format_output_exists,
)

__all__ = [
    "GENERATION_SEED",
    "GEN_PARAMS",
    "ConversionError",
    "ConversionReport",
    "convert_hyg_catalog",
    "build_parser",
    "main",
]

GENERATION_SEED = 42
GEN_PARAMS = (0.0,) * 8

ROW_ERROR_CODES = frozenset(
    ("missing_number", "invalid_number", "non_finite", "zero_position", "negative_distance")
)

HELP_DESCRIPTION = "Convert an HYG v42 CSV file to a TheStars STRC catalog."
HELP_INPUT = "Input HYG v42 CSV path."
HELP_OUTPUT = "Output catalog path."
HELP_NAME = "Catalog display name."
HELP_LIMIT = "Keep only the brightest N stars; 0 keeps all valid stars."
HELP_STRICT = "Fail on the first invalid input row."
HELP_OVERWRITE = "Replace an existing output file."


class ConversionError(Exception):
    """Expected conversion or output failure for API callers and CLI handling."""

    def __init__(
        self,
        code: str,
        message: str,
        path: str | Path | None = None,
        line: int | None = None,
        field: str | None = None,
    ) -> None:
        super().__init__(message)
        self.code = code
        self.message = message
        self.path = Path(path) if path is not None else None
        self.line = line
        self.field = field


def _limit_type(value: str) -> int:
    try:
        parsed = int(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(
            f"invalid limit {value!r}: expected a non-negative integer"
        ) from exc
    if parsed < 0:
        raise argparse.ArgumentTypeError(f"limit must be non-negative, got {parsed}")
    return parsed


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=HELP_DESCRIPTION,
        formatter_class=lambda prog: argparse.HelpFormatter(prog, max_help_position=30, width=120),
    )
    parser.add_argument("-i", "--input", required=True, help=HELP_INPUT)
    parser.add_argument("-o", "--output", required=True, help=HELP_OUTPUT)
    parser.add_argument("--name", default=None, help=HELP_NAME)
    parser.add_argument("--limit", type=_limit_type, default=0, help=HELP_LIMIT)
    parser.add_argument("--strict", action="store_true", help=HELP_STRICT)
    parser.add_argument("--overwrite", action="store_true", help=HELP_OVERWRITE)
    return parser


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
            f"Failed to write output catalog {output_path}: {exc}",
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


def convert_hyg_catalog(
    input_path: str | Path,
    output_path: str | Path,
    display_name: str | None = None,
    limit: int = 0,
    strict: bool = False,
    overwrite: bool = False,
    rotation: tuple[float, float, float] = (0.0, 0.0, 0.0),
    date: str = "",
) -> ConversionReport:
    if isinstance(limit, bool) or not isinstance(limit, int) or limit < 0:
        raise ConversionError(
            "invalid_limit",
            f"Invalid limit {limit!r}: limit must be a non-negative integer",
        )
    if input_path is None or str(input_path) == "":
        raise ConversionError("invalid_input_path", "Input path must not be empty")
    if output_path is None or str(output_path) == "":
        raise ConversionError(
            "invalid_output_path",
            "Output path must not be empty",
            path=output_path,
        )
    if display_name is not None and not isinstance(display_name, str):
        raise ConversionError(
            "invalid_metadata",
            "Display name must be a string or None",
            path=output_path,
        )

    input_p = Path(input_path)
    output_p = Path(output_path)
    parent_dir = output_p.parent
    if not parent_dir.is_dir():
        raise ConversionError(
            "missing_parent",
            f"Output parent directory does not exist or is not a directory: {parent_dir}",
            path=output_p,
        )
    if output_p.is_dir():
        raise ConversionError(
            "invalid_output_path",
            f"Output path is an existing directory: {output_p}",
            path=output_p,
        )
    if not overwrite and output_p.exists():
        raise ConversionError(
            "output_exists",
            format_output_exists(output_p),
            path=output_p,
            field="overwrite",
        )

    try:
        result = transform_hyg_csv(input_p, strict=strict)
    except HygCsvError as exc:
        if exc.code in ROW_ERROR_CODES and exc.line is not None:
            message = format_csv_row_error(exc.line, exc.message, exc.field)
        else:
            message = f"Invalid CSV input {input_p}: {exc.message}"
        raise ConversionError(
            exc.code,
            message,
            path=input_p,
            line=exc.line,
            field=exc.field,
        ) from exc
    except OSError as exc:
        raise ConversionError(
            "input_read_failed",
            f"Failed to read input CSV {input_p}: {exc.strerror or str(exc)}",
            path=input_p,
        ) from exc

    if result.accepted_count == 0:
        raise ConversionError("csv_empty", format_csv_empty(input_p), path=input_p)

    sorted_stars = sorted(result.stars, key=lambda star: star.apparent_magnitude)
    selected_stars = tuple(sorted_stars if limit == 0 else sorted_stars[:limit])
    written_count = len(selected_stars)
    hero_count = sum(1 for star in selected_stars if star.is_hero)

    header_flags = HEADER_FLAG_READ_ONLY
    if display_name is not None and display_name != "":
        header_flags |= HEADER_FLAG_HAS_CUSTOM_NAME
    header = StrcHeader(
        version=EXPORT_VERSION,
        flags=header_flags,
        generation_seed=GENERATION_SEED,
        gen_params=GEN_PARAMS,
        rotation=rotation,
        display_name="" if display_name is None else display_name,
        date=date,
    )
    try:
        data = encode(StrcCatalog(header=header, stars=selected_stars))
    except StrcFormatError as exc:
        raise ConversionError(
            "invalid_metadata",
            f"Invalid catalog metadata or record values: {exc}",
            path=output_p,
        ) from exc

    _write_bytes_atomic(output_p, data, overwrite)

    return ConversionReport(
        input_path=input_p,
        output_path=output_p,
        total_count=result.total_count,
        accepted_count=result.accepted_count,
        filtered_count=result.filtered_count,
        rejected_count=result.rejected_count,
        written_count=written_count,
        hero_count=hero_count,
        limit=limit,
        bytes_written=len(data),
        diagnostics=result.diagnostics,
    )


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        report = convert_hyg_catalog(
            input_path=args.input,
            output_path=args.output,
            display_name=args.name,
            limit=args.limit,
            strict=args.strict,
            overwrite=args.overwrite,
        )
    except ConversionError as exc:
        print(exc.message, file=sys.stderr)
        return 1

    print(format_conversion_report(report))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
