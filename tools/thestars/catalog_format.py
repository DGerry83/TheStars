"""Checked little-endian STRC v4-v6 catalog codec (Python standard library only).

Binary layout (256-byte header, 48-byte records):
- Common header: magic ``<I`` at 0 (0x53545243), version ``<H`` at 4 (4/5/6 only),
  header flags ``<H`` at 6, star_count ``<i`` at 8, hero_count ``<i`` at 12,
  generation_seed ``<i`` at 16, gen_params ``<8f`` at 20..52.
- v4: display_name 64 bytes at 52, date 32 bytes at 116, reserved 108 bytes at
  148..256; no rotation on disk (decoded rotation is ``(0.0, 0.0, 0.0)``).
- v5/v6: rotation ``<3f`` at 52..64, display_name 64 bytes at 64, date 32 bytes at
  128, reserved 96 bytes at 160..256.
- Records start at byte 256 with stride 48 and format ``<ifiiffffffff``:
  hip (int32), distance_pc (float32, 0.0 = unknown -> None), spectral (int32:
  0=O..7=L, 255=Unknown), flags (int32 word; bit 0 = Hero), dir_x/dir_y/dir_z,
  apparent_magnitude, color_r/color_g/color_b, temperature_k.

Header flag bits: bit 0 ReadOnly (1), bit 1 HasCustomName (2), bit 2 IsProcedural
(4, valid mask 0x7 only for v6; v4/v5 valid mask is 0x3).

Canonical mappings:
- Decoded star origin is ``CatalogOrigin.Procedural`` when IsProcedural is set and
  ``CatalogOrigin.Hyg`` otherwise. ``SourceRecordId.from_legacy`` maps nonzero HIP
  to its exact uint32 bit pattern and zero HIP to ``(1 << 63) | ordinal`` using the
  0-based catalog ordinal; ``to_legacy_hipparcos`` inverts that mapping for disk.
- Duplicate nonzero disk HIPs are not rejected by this codec; cross-record
  uniqueness belongs to full canonical catalog validation.
- Strings decode strictly from bytes before the first NUL as UTF-8. Encode
  rejects embedded NULs, names over 63 UTF-8 bytes, and dates over 31 UTF-8 bytes.

Public entry points: ``decode(data)`` -> ``StrcCatalog`` (any supported version)
and ``encode(catalog)`` -> ``bytes`` (always v6). Invalid inputs raise
``StrcFormatError`` (a ``ValueError`` subclass) with ``code``, ``field``, and
``message`` attributes before any catalog is returned.
"""

from __future__ import annotations

import math
import struct
from dataclasses import dataclass
from enum import IntEnum, IntFlag
from typing import Sequence

MAGIC = 0x53545243
HEADER_SIZE = 256
RECORD_SIZE = 48
SUPPORTED_VERSIONS = (4, 5, 6)
EXPORT_VERSION = 6

HEADER_FLAG_READ_ONLY = 1
HEADER_FLAG_HAS_CUSTOM_NAME = 2
HEADER_FLAG_IS_PROCEDURAL = 4
HEADER_FLAGS_MASK_LEGACY = 0x3
HEADER_FLAGS_MASK_V6 = 0x7

FLAG_IS_HERO = 1

DIRECTION_UNIT_TOLERANCE = 1e-4
DISPLAY_NAME_FIELD_SIZE = 64
DATE_FIELD_SIZE = 32
DISPLAY_NAME_MAX_BYTES = 63
DATE_MAX_BYTES = 31
GEN_PARAMS_COUNT = 8

ZERO_HIP_MARKER = 1 << 63
ZERO_HIP_ORDINAL_MASK = ZERO_HIP_MARKER - 1

INT32_MIN = -(1 << 31)
INT32_MAX = (1 << 31) - 1
UINT32_MASK = (1 << 32) - 1
UINT64_MASK = (1 << 64) - 1

RECORD_FORMAT = "<ifiiffffffff"
RECORD_STRUCT = struct.Struct(RECORD_FORMAT)
HEADER_PREFIX_STRUCT = struct.Struct("<IHHiii")
GEN_PARAMS_STRUCT = struct.Struct("<8f")
ROTATION_STRUCT = struct.Struct("<3f")

VALID_SPECTRAL_VALUES = frozenset((0, 1, 2, 3, 4, 5, 6, 7, 255))


class StrcFormatError(ValueError):
    """Raised when STRC bytes or catalog values fail checked validation."""

    def __init__(self, code: str, field: str, message: str) -> None:
        super().__init__(f"{field}: {message} [{code}]")
        self.code = code
        self.field = field
        self.message = message


class SpectralType(IntEnum):
    O = 0
    B = 1
    A = 2
    F = 3
    G = 4
    K = 5
    M = 6
    L = 7
    Unknown = 255


class CatalogOrigin(IntEnum):
    Hyg = 0
    Legacy = 1
    Procedural = 2
    Synthetic = 3


class StarFlags(IntFlag):
    None_ = 0
    Hero = 1


@dataclass(frozen=True)
class SourceRecordId:
    origin: CatalogOrigin
    value: int

    @classmethod
    def from_legacy(
        cls,
        origin: CatalogOrigin | int,
        legacy_hip: int,
        catalog_ordinal: int,
    ) -> SourceRecordId:
        try:
            origin_value = CatalogOrigin(origin)
        except (ValueError, TypeError) as exc:
            raise StrcFormatError("invalid_origin", "origin", "unsupported catalog origin") from exc
        if isinstance(legacy_hip, bool) or not isinstance(legacy_hip, int):
            raise StrcFormatError("invalid_hip", "hip", "legacy HIP must be an int32")
        if legacy_hip < INT32_MIN or legacy_hip > INT32_MAX:
            raise StrcFormatError("invalid_hip", "hip", "legacy HIP must fit in int32")
        if isinstance(catalog_ordinal, bool) or not isinstance(catalog_ordinal, int):
            raise StrcFormatError("invalid_ordinal", "ordinal", "catalog ordinal must be an integer")
        if catalog_ordinal < 0 or catalog_ordinal > ZERO_HIP_ORDINAL_MASK:
            raise StrcFormatError("invalid_ordinal", "ordinal", "catalog ordinal must fit below bit 63")
        if legacy_hip == 0:
            value = ZERO_HIP_MARKER | catalog_ordinal
        else:
            value = legacy_hip & UINT32_MASK
        return cls(origin=origin_value, value=value)

    @property
    def is_synthesized_zero_hip(self) -> bool:
        return (self.value & ZERO_HIP_MARKER) != 0

    def to_legacy_hipparcos(self) -> int:
        if self.is_synthesized_zero_hip:
            return 0
        low = self.value & UINT32_MASK
        return low - (1 << 32) if low >= (1 << 31) else low


@dataclass(frozen=True)
class StarRecord:
    source_id: SourceRecordId
    distance_pc: float | None
    spectral_type: int
    flags: int
    direction: tuple[float, float, float]
    apparent_magnitude: float
    color: tuple[float, float, float]
    temperature_k: float

    @property
    def is_hero(self) -> bool:
        return (int(self.flags) & FLAG_IS_HERO) != 0


@dataclass(frozen=True)
class StrcHeader:
    version: int = EXPORT_VERSION
    flags: int = 0
    generation_seed: int = 0
    gen_params: tuple[float, ...] = (0.0,) * GEN_PARAMS_COUNT
    rotation: tuple[float, float, float] = (0.0, 0.0, 0.0)
    display_name: str = ""
    date: str = ""

    @property
    def read_only(self) -> bool:
        return (self.flags & HEADER_FLAG_READ_ONLY) != 0

    @property
    def has_custom_name(self) -> bool:
        return (self.flags & HEADER_FLAG_HAS_CUSTOM_NAME) != 0

    @property
    def is_procedural(self) -> bool:
        return (self.flags & HEADER_FLAG_IS_PROCEDURAL) != 0


@dataclass(frozen=True)
class StrcCatalog:
    header: StrcHeader
    stars: tuple[StarRecord, ...]

    def __post_init__(self) -> None:
        object.__setattr__(self, "stars", tuple(self.stars))

    @property
    def star_count(self) -> int:
        return len(self.stars)

    @property
    def hero_count(self) -> int:
        return sum(1 for star in self.stars if star.is_hero)


def header_flags_mask_for_version(version: int) -> int:
    return HEADER_FLAGS_MASK_V6 if version == 6 else HEADER_FLAGS_MASK_LEGACY


def _is_finite_number(value: object) -> bool:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return False
    try:
        return math.isfinite(value)
    except (OverflowError, ValueError):
        return False


def _validate_float_sequence(values: Sequence[float], count: int, field: str) -> tuple[float, ...]:
    if isinstance(values, (str, bytes)) or not isinstance(values, Sequence) or len(values) != count:
        raise StrcFormatError("invalid_field_count", field, f"expected {count} numeric components")
    for component in values:
        if not _is_finite_number(component):
            raise StrcFormatError("non_finite", field, "component must be finite")
    return tuple(float(v) for v in values)


def _validate_star_values(record: StarRecord, prefix: str) -> None:
    if not isinstance(record.source_id, SourceRecordId):
        raise StrcFormatError("invalid_source_id", f"{prefix}.source_id", "expected SourceRecordId")
    if (
        isinstance(record.source_id.value, bool)
        or not isinstance(record.source_id.value, int)
        or record.source_id.value < 0
        or record.source_id.value > UINT64_MASK
    ):
        raise StrcFormatError("invalid_source_id", f"{prefix}.source_id", "source ID value must fit uint64")

    if record.distance_pc is not None:
        if not _is_finite_number(record.distance_pc):
            raise StrcFormatError("non_finite", f"{prefix}.distance_pc", "distance must be finite or None")
        if record.distance_pc <= 0.0:
            raise StrcFormatError("invalid_distance", f"{prefix}.distance_pc", "present distance must be > 0 pc")

    spectral_raw = int(record.spectral_type) if isinstance(record.spectral_type, (int, SpectralType)) and not isinstance(record.spectral_type, bool) else None
    if spectral_raw not in VALID_SPECTRAL_VALUES:
        raise StrcFormatError("invalid_spectral", f"{prefix}.spectral_type", "spectral type must be 0..7 or 255")

    if isinstance(record.flags, bool) or not isinstance(record.flags, (int, StarFlags)):
        raise StrcFormatError("invalid_flags", f"{prefix}.flags", "star flags must be an integer bitfield")
    flags_u32 = int(record.flags) & UINT32_MASK
    if flags_u32 & ~FLAG_IS_HERO:
        raise StrcFormatError("invalid_flags", f"{prefix}.flags", "unknown star flag bits set")

    direction = _validate_float_sequence(record.direction, 3, f"{prefix}.direction")
    x, y, z = direction
    length = math.sqrt(x * x + y * y + z * z)
    if abs(length - 1.0) > DIRECTION_UNIT_TOLERANCE:
        raise StrcFormatError(
            "non_unit_direction",
            f"{prefix}.direction",
            "direction must have unit Euclidean length within 1e-4",
        )

    if not _is_finite_number(record.apparent_magnitude):
        raise StrcFormatError("non_finite", f"{prefix}.apparent_magnitude", "magnitude must be finite")

    color = _validate_float_sequence(record.color, 3, f"{prefix}.color")
    if any(component < 0.0 for component in color):
        raise StrcFormatError("invalid_color", f"{prefix}.color", "color components must be >= 0")

    if not _is_finite_number(record.temperature_k):
        raise StrcFormatError("non_finite", f"{prefix}.temperature_k", "temperature must be finite")
    if record.temperature_k <= 0.0:
        raise StrcFormatError("invalid_temperature", f"{prefix}.temperature_k", "temperature must be > 0 K")


def _validate_header_values(header: StrcHeader, version: int) -> tuple[int, tuple[float, ...], tuple[float, float, float]]:
    if not isinstance(header.flags, int) or isinstance(header.flags, bool) or header.flags < 0:
        raise StrcFormatError("invalid_header_flags", "header.flags", "header flags must be a non-negative integer")
    allowed_mask = header_flags_mask_for_version(version)
    if header.flags & ~allowed_mask:
        raise StrcFormatError("invalid_header_flags", "header.flags", f"header flags exceed mask 0x{allowed_mask:X} for v{version}")

    if (
        isinstance(header.generation_seed, bool)
        or not isinstance(header.generation_seed, int)
        or header.generation_seed < INT32_MIN
        or header.generation_seed > INT32_MAX
    ):
        raise StrcFormatError("invalid_seed", "header.generation_seed", "generation seed must fit int32")

    gen_params = _validate_float_sequence(header.gen_params, GEN_PARAMS_COUNT, "header.gen_params")
    rotation = _validate_float_sequence(header.rotation, 3, "header.rotation")
    if version >= 5:
        if any(component < 0.0 or component > 360.0 for component in rotation):
            raise StrcFormatError("invalid_rotation", "header.rotation", "rotation components must be within [0, 360]")
    elif any(component != 0.0 for component in rotation):
        raise StrcFormatError("invalid_rotation", "header.rotation", "v4 header does not store non-zero rotation")

    return header.flags, gen_params, rotation


def _encode_string_field(value: str, max_bytes: int, field: str) -> bytes:
    if not isinstance(value, str):
        raise StrcFormatError("invalid_string", field, "expected string value")
    if "\x00" in value:
        raise StrcFormatError("invalid_string", field, "embedded NUL is not allowed on encode")
    encoded = value.encode("utf-8")
    if len(encoded) > max_bytes:
        raise StrcFormatError("invalid_string", field, f"UTF-8 length exceeds {max_bytes} bytes")
    return encoded


def _decode_string_field(raw: bytes, field: str) -> str:
    prefix = raw.split(b"\x00", 1)[0]
    try:
        return prefix.decode("utf-8", errors="strict")
    except UnicodeDecodeError as exc:
        raise StrcFormatError("invalid_utf8", field, "field is not valid UTF-8") from exc


def _encode_version(catalog: StrcCatalog, version: int) -> bytes:
    """Encode checked bytes for an explicit supported version (fixture tooling use)."""
    if version not in SUPPORTED_VERSIONS:
        raise StrcFormatError("unsupported_version", "version", f"unsupported STRC version {version!r}")
    if not isinstance(catalog, StrcCatalog) or not isinstance(catalog.header, StrcHeader):
        raise StrcFormatError("invalid_type", "catalog", "expected StrcCatalog with StrcHeader")

    header = catalog.header
    header_flags, gen_params, rotation = _validate_header_values(header, version)
    name_bytes = _encode_string_field(header.display_name, DISPLAY_NAME_MAX_BYTES, "header.display_name")
    date_bytes = _encode_string_field(header.date, DATE_MAX_BYTES, "header.date")

    star_count = len(catalog.stars)
    if star_count > INT32_MAX:
        raise StrcFormatError("invalid_count", "star_count", "star count exceeds int32")

    for index, star in enumerate(catalog.stars):
        if not isinstance(star, StarRecord):
            raise StrcFormatError("invalid_type", f"stars[{index}]", "expected StarRecord")
        _validate_star_values(star, f"stars[{index}]")
    hero_count = catalog.hero_count

    buffer = bytearray(HEADER_SIZE)
    HEADER_PREFIX_STRUCT.pack_into(
        buffer,
        0,
        MAGIC,
        version,
        header_flags,
        star_count,
        hero_count,
        header.generation_seed,
    )
    GEN_PARAMS_STRUCT.pack_into(buffer, 20, *gen_params)

    if version >= 5:
        ROTATION_STRUCT.pack_into(buffer, 52, *rotation)
        name_offset = 64
    else:
        name_offset = 52
    date_offset = name_offset + DISPLAY_NAME_FIELD_SIZE
    buffer[name_offset : name_offset + len(name_bytes)] = name_bytes
    buffer[date_offset : date_offset + len(date_bytes)] = date_bytes

    for star in catalog.stars:
        hip = star.source_id.to_legacy_hipparcos()
        distance = 0.0 if star.distance_pc is None else star.distance_pc
        buffer.extend(
            RECORD_STRUCT.pack(
                hip,
                distance,
                int(star.spectral_type),
                int(star.flags) & UINT32_MASK,
                *star.direction,
                star.apparent_magnitude,
                *star.color,
                star.temperature_k,
            )
        )
    return bytes(buffer)


def encode(catalog: StrcCatalog) -> bytes:
    """Encode a checked catalog as canonical STRC v6 bytes."""
    return _encode_version(catalog, EXPORT_VERSION)


def decode(data: bytes | bytearray | memoryview) -> StrcCatalog:
    """Decode and validate one complete STRC v4, v5, or v6 byte string."""
    if not isinstance(data, (bytes, bytearray, memoryview)):
        raise StrcFormatError("invalid_type", "data", "decode expects bytes-like input")
    raw = bytes(data) if not isinstance(data, bytes) else data

    if len(raw) < HEADER_SIZE:
        raise StrcFormatError("truncated", "file_size", f"file shorter than {HEADER_SIZE}-byte header")

    magic, version, header_flags, star_count, hero_count, generation_seed = HEADER_PREFIX_STRUCT.unpack_from(raw, 0)
    if magic != MAGIC:
        raise StrcFormatError("bad_magic", "magic", f"magic 0x{magic:08X} != 0x{MAGIC:08X}")
    if version not in SUPPORTED_VERSIONS:
        raise StrcFormatError("unsupported_version", "version", f"unsupported STRC version {version}")
    if header_flags & ~header_flags_mask_for_version(version):
        raise StrcFormatError(
            "invalid_header_flags",
            "header.flags",
            f"header flags 0x{header_flags:X} exceed version mask",
        )
    if star_count < 0:
        raise StrcFormatError("invalid_count", "star_count", "star count is negative")
    if hero_count < 0:
        raise StrcFormatError("invalid_count", "hero_count", "hero count is negative")

    expected_size = HEADER_SIZE + RECORD_SIZE * star_count
    if len(raw) < expected_size:
        raise StrcFormatError("truncated", "file_size", f"size {len(raw)} < expected {expected_size}")
    if len(raw) > expected_size:
        raise StrcFormatError("trailing_bytes", "file_size", f"size {len(raw)} > expected {expected_size}")

    gen_params = _validate_float_sequence(
        GEN_PARAMS_STRUCT.unpack_from(raw, 20), GEN_PARAMS_COUNT, "header.gen_params"
    )
    if version >= 5:
        rotation = _validate_float_sequence(ROTATION_STRUCT.unpack_from(raw, 52), 3, "header.rotation")
        if any(component < 0.0 or component > 360.0 for component in rotation):
            raise StrcFormatError("invalid_rotation", "header.rotation", "rotation components must be within [0, 360]")
        name_offset = 64
    else:
        rotation = (0.0, 0.0, 0.0)
        name_offset = 52

    display_name = _decode_string_field(
        raw[name_offset : name_offset + DISPLAY_NAME_FIELD_SIZE], "header.display_name"
    )
    date_offset = name_offset + DISPLAY_NAME_FIELD_SIZE
    date = _decode_string_field(raw[date_offset : date_offset + DATE_FIELD_SIZE], "header.date")

    origin = CatalogOrigin.Procedural if (header_flags & HEADER_FLAG_IS_PROCEDURAL) else CatalogOrigin.Hyg
    stars: list[StarRecord] = []
    for index in range(star_count):
        offset = HEADER_SIZE + RECORD_SIZE * index
        (
            hip,
            distance,
            spectral,
            record_flags_signed,
            dx,
            dy,
            dz,
            magnitude,
            color_r,
            color_g,
            color_b,
            temperature,
        ) = RECORD_STRUCT.unpack_from(raw, offset)
        prefix = f"stars[{index}]"
        record_flags = record_flags_signed & UINT32_MASK
        record = StarRecord(
            source_id=SourceRecordId.from_legacy(origin, hip, index),
            distance_pc=None if distance == 0.0 else distance,
            spectral_type=spectral,
            flags=record_flags,
            direction=(dx, dy, dz),
            apparent_magnitude=magnitude,
            color=(color_r, color_g, color_b),
            temperature_k=temperature,
        )
        _validate_star_values(record, prefix)
        stars.append(record)

    actual_hero_count = sum(1 for star in stars if star.is_hero)
    if hero_count != actual_hero_count:
        raise StrcFormatError(
            "hero_count_mismatch",
            "hero_count",
            f"header hero_count {hero_count} != hero-flagged records {actual_hero_count}",
        )

    header = StrcHeader(
        version=version,
        flags=header_flags,
        generation_seed=generation_seed,
        gen_params=gen_params,
        rotation=rotation,
        display_name=display_name,
        date=date,
    )
    return StrcCatalog(header=header, stars=tuple(stars))
