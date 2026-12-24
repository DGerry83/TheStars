#!/usr/bin/env python3
"""Build the full HYG real-sky STRC catalog through the C12 converter API."""

from __future__ import annotations

import argparse
from pathlib import Path
import sys

_TOOLS_DIR = Path(__file__).resolve().parent
if str(_TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(_TOOLS_DIR))

from convert_hyg import ConversionError, convert_hyg_catalog  # noqa: E402
from thestars.reports import ConversionReport, format_conversion_report  # noqa: E402

DISPLAY_NAME = "HYG v42 Full Catalog (Real Sky)"
ROTATION = (290.0, 0.0, 23.33)
DATE = "2026-12-24T00:00:00Z"

HELP_INPUT = "Input HYG v42 CSV path."
HELP_OUTPUT = "Output catalog path."
HELP_OVERWRITE = "Replace an existing output file."


def build_real_sky(
    input_path: str | Path,
    output_path: str | Path,
    overwrite: bool = False,
) -> ConversionReport:
    return convert_hyg_catalog(
        input_path=input_path,
        output_path=output_path,
        display_name=DISPLAY_NAME,
        limit=0,
        strict=False,
        overwrite=overwrite,
        rotation=ROTATION,
        date=DATE,
    )


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Build a checked real-sky STRC catalog with approved metadata.",
        formatter_class=lambda prog: argparse.HelpFormatter(prog, max_help_position=30, width=120),
    )
    parser.add_argument("-i", "--input", required=True, help=HELP_INPUT)
    parser.add_argument("-o", "--output", required=True, help=HELP_OUTPUT)
    parser.add_argument("--overwrite", action="store_true", help=HELP_OVERWRITE)
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        report = build_real_sky(args.input, args.output, overwrite=args.overwrite)
    except ConversionError as exc:
        print(exc.message, file=sys.stderr)
        return 1

    print(format_conversion_report(report))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
