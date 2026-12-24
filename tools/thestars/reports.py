"""Stable conversion and validation report models and approved message formatting."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

from .hyg_csv import HygDiagnostic

MSG_CONVERSION_SUMMARY = "Converted {accepted} stars; skipped {rejected} rows."
MSG_CATALOG_WRITTEN = "Wrote {path} ({count} stars)."
MSG_CSV_ROW = "CSV row {line}: {error}"
MSG_CSV_EMPTY = "No valid stars were found in {path}."
MSG_OUTPUT_EXISTS = "Output exists: {path}. Use --overwrite to replace it."
MSG_VALIDATION_PASSED = "Validation passed: {path} ({count} stars)."
MSG_VALIDATION_FAILED = "Validation failed: {path}: {error}"


@dataclass(frozen=True)
class ConversionReport:
    input_path: Path
    output_path: Path
    total_count: int
    accepted_count: int
    filtered_count: int
    rejected_count: int
    written_count: int
    hero_count: int
    limit: int
    bytes_written: int
    diagnostics: tuple[HygDiagnostic, ...] = ()

    def __post_init__(self) -> None:
        object.__setattr__(self, "input_path", Path(self.input_path))
        object.__setattr__(self, "output_path", Path(self.output_path))
        object.__setattr__(self, "diagnostics", tuple(self.diagnostics))


def format_conversion_summary(accepted: int, skipped: int) -> str:
    return MSG_CONVERSION_SUMMARY.format(accepted=accepted, rejected=skipped)


def format_catalog_written(path: str | Path, count: int) -> str:
    return MSG_CATALOG_WRITTEN.format(path=str(path), count=count)


def format_conversion_report(report: ConversionReport) -> str:
    summary = format_conversion_summary(
        report.accepted_count,
        report.filtered_count + report.rejected_count,
    )
    written = format_catalog_written(report.output_path, report.written_count)
    return f"{summary}\n{written}"


def format_csv_row_error(line: int, message: str, field: str | None = None) -> str:
    error = f"{field}: {message}" if field is not None else message
    return MSG_CSV_ROW.format(line=line, error=error)


def format_csv_empty(path: str | Path) -> str:
    return MSG_CSV_EMPTY.format(path=str(path))


def format_output_exists(path: str | Path) -> str:
    return MSG_OUTPUT_EXISTS.format(path=str(path))


def format_validation_passed(path: str | Path, count: int) -> str:
    return MSG_VALIDATION_PASSED.format(path=str(path), count=count)


def format_validation_failed(path: str | Path, error: str) -> str:
    return MSG_VALIDATION_FAILED.format(path=str(path), error=error)
