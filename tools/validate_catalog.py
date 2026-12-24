#!/usr/bin/env python3
"""Validate one explicit STRC v4-v6 catalog file."""

from __future__ import annotations

import argparse
from pathlib import Path
import sys

_TOOLS_DIR = Path(__file__).resolve().parent
if str(_TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(_TOOLS_DIR))

from thestars.catalog_format import StrcCatalog, StrcFormatError, decode  # noqa: E402
from thestars.reports import format_validation_failed, format_validation_passed  # noqa: E402

DESCRIPTION = "Validate a TheStars or legacy STRC catalog."
HELP_INPUT = "Input catalog path."


def validate_catalog_file(path: str | Path) -> StrcCatalog:
    catalog = decode(Path(path).read_bytes())
    seen: set[tuple[int, int]] = set()
    for index, star in enumerate(catalog.stars):
        key = (int(star.source_id.origin), star.source_id.value)
        if key in seen:
            raise StrcFormatError(
                "duplicate_source_id",
                f"stars[{index}].source_id",
                f"duplicate source ID {star.source_id.value} (origin {key[0]})",
            )
        seen.add(key)
    return catalog


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=DESCRIPTION,
        formatter_class=lambda prog: argparse.HelpFormatter(prog, max_help_position=30, width=120),
    )
    parser.add_argument("input", help=HELP_INPUT)
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    path_label = args.input
    try:
        catalog = validate_catalog_file(path_label)
    except StrcFormatError as exc:
        detail = f"{exc.field}: {exc.message}" if exc.field else exc.message
        print(format_validation_failed(path_label, detail), file=sys.stderr)
        return 1
    except OSError as exc:
        print(format_validation_failed(path_label, exc.strerror or str(exc)), file=sys.stderr)
        return 1

    print(format_validation_passed(path_label, catalog.star_count))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
