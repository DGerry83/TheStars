"""Checked typed HYG CSV row reading and transformation into C07 StarRecord values.

Header requirements: all ten REQUIRED_COLUMNS must be present (cell values for
optional-like columns such as hip/ci/dist/proper/spect may be empty). Domain
filters (Sol and finite distance >= 100000 pc) skip in both strict and lenient
modes. Invalid rows raise HygCsvError in strict mode or record a diagnostic and
increment rejected_count in lenient mode. Zero accepted rows returns a result
with accepted_count == 0; the C12 CLI owns the csv_empty failure policy.

Ordering inside transform_row: Sol filter, parallax filter, position parse and
zero-position check, magnitude parse, distance resolution, color/temperature,
normalization + single Y negation, HIP/ID mapping, hero flags, spectral mapping.

Paths ending in .csv.gz (case-insensitive) are read as gzip text streams through
gzip.open; other paths are read as plain UTF-8 text files.
Physical line numbers use csv.DictReader.line_num (1-based physical line where
the record ends, equal to the row's physical line for single-line rows). Zero-HIP
IDs use row.row_index (0-based source data-row ordinal among DictReader rows).
"""

from __future__ import annotations

import csv
from dataclasses import dataclass
import gzip
import math
import zlib
from pathlib import Path

from .catalog_format import (
    FLAG_IS_HERO,
    INT32_MAX,
    INT32_MIN,
    CatalogOrigin,
    SourceRecordId,
    StarRecord,
)
from .color import (
    POSITION_EPSILON,
    blackbody_rgb,
    color_index_to_temp,
    normalize_direction,
    spectral_type_to_enum,
)

__all__ = [
    "REQUIRED_COLUMNS",
    "MAX_DISTANCE_PC",
    "HygCsvError",
    "HygDiagnostic",
    "HygSourceRow",
    "HygTransformResult",
    "HygCsvReader",
    "HygStarTransform",
    "transform_hyg_csv",
    "normalize_direction",
]

REQUIRED_COLUMNS = ("id", "hip", "x", "y", "z", "mag", "ci", "dist", "proper", "spect")
MAX_DISTANCE_PC = 100000.0


class HygCsvError(ValueError):
    """Checked HYG CSV schema, encoding, or row error."""

    def __init__(
        self,
        code: str,
        line: int | None,
        field: str | None,
        message: str,
    ) -> None:
        location = f"line {line}, field {field}: " if line is not None else ""
        super().__init__(f"{location}{message} [{code}]")
        self.code = code
        self.line = line
        self.field = field
        self.message = message


@dataclass(frozen=True)
class HygDiagnostic:
    line: int
    field: str | None
    code: str
    message: str


@dataclass(frozen=True)
class HygSourceRow:
    line: int
    row_index: int
    fields: dict[str, str | None]


@dataclass(frozen=True)
class HygTransformResult:
    stars: tuple[StarRecord, ...]
    diagnostics: tuple[HygDiagnostic, ...]
    total_count: int
    accepted_count: int
    filtered_count: int
    rejected_count: int

    def __post_init__(self) -> None:
        object.__setattr__(self, "stars", tuple(self.stars))
        object.__setattr__(self, "diagnostics", tuple(self.diagnostics))

    @property
    def hero_count(self) -> int:
        return sum(1 for star in self.stars if star.is_hero)


class HygCsvReader:
    """Reads an explicit UTF-8 CSV file through csv.DictReader."""

    def __init__(self, path: str | Path) -> None:
        self.path = Path(path)

    def read_rows(self) -> tuple[HygSourceRow, ...]:
        rows: list[HygSourceRow] = []
        try:
            with self._open_stream() as handle:
                reader = csv.DictReader(handle)
                fieldnames = reader.fieldnames
                header_line = reader.line_num or 1
                available = set(fieldnames) if fieldnames else set()
                missing = [name for name in REQUIRED_COLUMNS if name not in available]
                if missing:
                    raise HygCsvError(
                        "missing_columns",
                        header_line,
                        missing[0],
                        f"missing required CSV columns: {', '.join(missing)}",
                    )

                row_index = 0
                for raw_row in reader:
                    fields = {
                        key: value
                        for key, value in raw_row.items()
                        if key is not None and isinstance(key, str)
                    }
                    rows.append(
                        HygSourceRow(
                            line=reader.line_num,
                            row_index=row_index,
                            fields=fields,
                        )
                    )
                    row_index += 1
        except UnicodeDecodeError as exc:
            raise HygCsvError(
                "invalid_utf8",
                None,
                None,
                f"CSV input is not valid UTF-8: {exc.reason}",
            ) from exc
        except (EOFError, zlib.error) as exc:
            raise HygCsvError(
                "invalid_gzip",
                None,
                None,
                f"Compressed CSV stream ended unexpectedly: {exc}",
            ) from exc
        return tuple(rows)

    def _open_stream(self):
        if str(self.path).lower().endswith(".csv.gz"):
            return gzip.open(self.path, mode="rt", encoding="utf-8", newline="")
        return open(self.path, "r", encoding="utf-8", newline="")


class HygStarTransform:
    """Converts HygSourceRow values into C07 StarRecord records."""

    def transform_row(self, row: HygSourceRow) -> StarRecord | None:
        fields = row.fields
        proper = (fields.get("proper") or "").strip()
        if proper == "Sol":
            return None

        dist_text = (fields.get("dist") or "").strip()
        dist_value: float | None = None
        if dist_text:
            try:
                dist_value = float(dist_text)
            except ValueError:
                dist_value = None
        if dist_value is not None and math.isfinite(dist_value) and dist_value >= MAX_DISTANCE_PC:
            return None

        x = self._required_float(fields.get("x"), "x", row.line)
        y = self._required_float(fields.get("y"), "y", row.line)
        z = self._required_float(fields.get("z"), "z", row.line)
        if all(abs(component) < POSITION_EPSILON for component in (x, y, z)):
            raise HygCsvError(
                "zero_position",
                row.line,
                "position",
                "position components are all below the 1e-4 zero threshold",
            )

        magnitude = self._required_float(fields.get("mag"), "mag", row.line)

        if dist_value is None or not math.isfinite(dist_value):
            distance_pc: float | None = None
        elif dist_value < 0.0:
            raise HygCsvError(
                "negative_distance",
                row.line,
                "dist",
                "negative distance is invalid",
            )
        elif dist_value == 0.0:
            distance_pc = None
        else:
            distance_pc = dist_value

        temperature = color_index_to_temp(fields.get("ci"))
        color = blackbody_rgb(temperature)

        dx, dy, dz = normalize_direction(x, y, z)
        direction = (dx, -dy, dz)

        hip_text = (fields.get("hip") or "").strip()
        legacy_hip = 0
        if hip_text:
            try:
                parsed_hip = int(hip_text)
                if INT32_MIN <= parsed_hip <= INT32_MAX:
                    legacy_hip = parsed_hip
            except ValueError:
                legacy_hip = 0
        source_id = SourceRecordId.from_legacy(CatalogOrigin.Hyg, legacy_hip, row.row_index)

        flags = FLAG_IS_HERO if (proper and proper != "Sol") else 0
        spectral_type = int(spectral_type_to_enum(fields.get("spect")))

        return StarRecord(
            source_id=source_id,
            distance_pc=distance_pc,
            spectral_type=spectral_type,
            flags=flags,
            direction=direction,
            apparent_magnitude=magnitude,
            color=color,
            temperature_k=temperature,
        )

    def transform_rows(
        self,
        rows,
        strict: bool = False,
    ) -> HygTransformResult:
        stars: list[StarRecord] = []
        diagnostics: list[HygDiagnostic] = []
        total_count = 0
        filtered_count = 0
        rejected_count = 0

        for row in rows:
            total_count += 1
            try:
                star = self.transform_row(row)
            except HygCsvError as exc:
                if strict:
                    raise
                rejected_count += 1
                diagnostics.append(
                    HygDiagnostic(
                        line=row.line if exc.line is None else exc.line,
                        field=exc.field,
                        code=exc.code,
                        message=exc.message,
                    )
                )
                continue

            if star is None:
                filtered_count += 1
            else:
                stars.append(star)

        return HygTransformResult(
            stars=tuple(stars),
            diagnostics=tuple(diagnostics),
            total_count=total_count,
            accepted_count=len(stars),
            filtered_count=filtered_count,
            rejected_count=rejected_count,
        )

    @staticmethod
    def _required_float(raw: str | None, field: str, line: int) -> float:
        if raw is None or raw.strip() == "":
            raise HygCsvError("missing_number", line, field, f"required numeric field {field} is missing")
        try:
            value = float(raw)
        except ValueError as exc:
            raise HygCsvError("invalid_number", line, field, f"{field} is not a valid number: {raw!r}") from exc
        if not math.isfinite(value):
            raise HygCsvError("non_finite", line, field, f"{field} must be finite")
        return value


def transform_hyg_csv(path: str | Path, strict: bool = False) -> HygTransformResult:
    rows = HygCsvReader(path).read_rows()
    return HygStarTransform().transform_rows(rows, strict=strict)
