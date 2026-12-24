import dataclasses
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DIR = REPO_ROOT / "tools"
TEST_DIR = Path(__file__).resolve().parent
for entry in (str(TOOLS_DIR), str(TEST_DIR)):
    if entry not in sys.path:
        sys.path.insert(0, entry)

from thestars.catalog_format import (
    EXPORT_VERSION,
    FLAG_IS_HERO,
    HEADER_FLAG_HAS_CUSTOM_NAME,
    HEADER_FLAG_IS_PROCEDURAL,
    HEADER_FLAG_READ_ONLY,
    HEADER_SIZE,
    MAGIC,
    RECORD_FORMAT,
    RECORD_SIZE,
    RECORD_STRUCT,
    SUPPORTED_VERSIONS,
    ZERO_HIP_MARKER,
    CatalogOrigin,
    SourceRecordId,
    SpectralType,
    StarFlags,
    StarRecord,
    StrcCatalog,
    StrcFormatError,
    StrcHeader,
    _encode_version,
    decode,
    encode,
)
import generate_catalog_fixtures as fixtures

DATA_DIR = REPO_ROOT / "tests" / "data"
GENERATOR_SCRIPT = TEST_DIR / "generate_catalog_fixtures.py"

FIXTURE_SHA256 = {
    4: "4a5389d8701cf9552d66a4746e7fa786114f19b0e3ca18f966239c4ea3215e45",
    5: "5fd7bd9bc7dee60a028b125d89cd01dd62125fe8234baf3f94b563806eb9433b",
    6: "54ca4f3462405c24c158502bf520630ba5b6a40f7728781e0961448cc39ac5ba",
}

FIXTURE_NAMES = {4: "minimal_v4.bin", 5: "minimal_v5.bin", 6: "minimal_v6.bin"}


def independent_expected_fixture_bytes(version):
    """Build expected 400-byte fixture using literal offsets/values only (no codec calls)."""
    buf = bytearray(400)
    buf[0:4] = bytes((0x43, 0x52, 0x54, 0x53))
    struct.pack_into("<H", buf, 4, version)
    struct.pack_into("<H", buf, 6, 3)
    struct.pack_into("<i", buf, 8, 3)
    struct.pack_into("<i", buf, 12, 1)
    struct.pack_into("<i", buf, 16, 42)
    # 20..52 are eight zero gen_param floats.
    if version == 4:
        name_offset = 52
        name_bytes = b"Minimal V4"
        date_offset = 116
    else:
        struct.pack_into("<f", buf, 52, 10.0)
        struct.pack_into("<f", buf, 56, 20.0)
        struct.pack_into("<f", buf, 60, 30.0)
        name_offset = 64
        name_bytes = b"Minimal V5" if version == 5 else b"Minimal V6"
        date_offset = 128

    buf[name_offset : name_offset + len(name_bytes)] = name_bytes
    date_bytes = b"2026-12-24T00:00:00Z"
    buf[date_offset : date_offset + len(date_bytes)] = date_bytes

    record_rows = (
        (10001, 10.0, 1, 1, 1.0, 0.0, 0.0, 1.25, 1.0, 0.5, 0.25, 10000.0),
        (0, 0.0, 2, 0, 0.0, 1.0, 0.0, 2.5, 0.25, 0.5, 1.0, 7500.0),
        (20002, 25.0, 255, 0, 0.0, 0.0, 1.0, -0.75, 1.0, 1.0, 1.0, 3200.0),
    )
    for index, row in enumerate(record_rows):
        struct.pack_into("<ifiiffffffff", buf, 256 + index * 48, *row)
    return bytes(buf)


class StrcTestCase(unittest.TestCase):
    def read_fixture(self, version):
        return (DATA_DIR / FIXTURE_NAMES[version]).read_bytes()

    def assertRejected(self, data, expected_code, expected_field=None):
        with self.assertRaises(StrcFormatError) as ctx:
            decode(data)
        self.assertEqual(ctx.exception.code, expected_code, ctx.exception)
        if expected_field is not None:
            self.assertEqual(ctx.exception.field, expected_field)
        return ctx.exception

    def make_valid_catalog(self):
        return fixtures.fixture_catalog(6)


class GoldenFixtureTests(StrcTestCase):
    def test_fixtures_exist_and_gitkeep_removed(self):
        for name in FIXTURE_NAMES.values():
            self.assertTrue((DATA_DIR / name).is_file(), name)
        self.assertFalse((DATA_DIR / ".gitkeep").exists())
        self.assertEqual(HEADER_SIZE, 256)
        self.assertEqual(RECORD_SIZE, 48)
        self.assertEqual(RECORD_FORMAT, "<ifiiffffffff")
        self.assertEqual(RECORD_STRUCT.size, 48)
        self.assertEqual(MAGIC, 0x53545243)

    def test_exact_bytes_and_offsets_all_versions(self):
        for version in SUPPORTED_VERSIONS:
            with self.subTest(version=version):
                data = self.read_fixture(version)
                expected = independent_expected_fixture_bytes(version)
                self.assertEqual(len(data), 400)
                self.assertEqual(data, expected)
                self.assertEqual(data[0:4], b"\x43\x52\x54\x53")
                self.assertEqual(struct.unpack_from("<I", data, 0)[0], 0x53545243)
                self.assertEqual(struct.unpack_from("<H", data, 4)[0], version)
                self.assertEqual(struct.unpack_from("<H", data, 6)[0], 3)
                self.assertEqual(struct.unpack_from("<i", data, 8)[0], 3)
                self.assertEqual(struct.unpack_from("<i", data, 12)[0], 1)
                self.assertEqual(struct.unpack_from("<i", data, 16)[0], 42)
                self.assertEqual(data[20:52], b"\x00" * 32)
                if version == 4:
                    self.assertEqual(data[52:62], b"Minimal V4")
                    self.assertEqual(data[62:116], b"\x00" * 54)
                    self.assertEqual(data[116:136], b"2026-12-24T00:00:00Z")
                    self.assertEqual(data[136:256], b"\x00" * 120)
                else:
                    self.assertEqual(struct.unpack_from("<3f", data, 52), (10.0, 20.0, 30.0))
                    self.assertEqual(data[64:74], f"Minimal V{version}".encode("ascii"))
                    self.assertEqual(data[74:128], b"\x00" * 54)
                    self.assertEqual(data[128:148], b"2026-12-24T00:00:00Z")
                    self.assertEqual(data[148:256], b"\x00" * 108)

    def test_independent_record_offsets(self):
        data = self.read_fixture(6)
        for index, base in enumerate((256, 304, 352)):
            with self.subTest(index=index):
                hip, dist, spec, flags = struct.unpack_from("<ifii", data, base)
                dx, dy, dz = struct.unpack_from("<3f", data, base + 16)
                mag = struct.unpack_from("<f", data, base + 28)[0]
                color = struct.unpack_from("<3f", data, base + 32)
                temp = struct.unpack_from("<f", data, base + 44)[0]
                if index == 0:
                    self.assertEqual((hip, dist, spec, flags), (10001, 10.0, 1, 1))
                    self.assertEqual((dx, dy, dz, mag), (1.0, 0.0, 0.0, 1.25))
                    self.assertEqual((color, temp), ((1.0, 0.5, 0.25), 10000.0))
                elif index == 1:
                    self.assertEqual((hip, dist, spec, flags), (0, 0.0, 2, 0))
                    self.assertEqual((dx, dy, dz, mag), (0.0, 1.0, 0.0, 2.5))
                    self.assertEqual((color, temp), ((0.25, 0.5, 1.0), 7500.0))
                else:
                    self.assertEqual((hip, dist, spec, flags), (20002, 25.0, 255, 0))
                    self.assertEqual((dx, dy, dz, mag), (0.0, 0.0, 1.0, -0.75))
                    self.assertEqual((color, temp), ((1.0, 1.0, 1.0), 3200.0))

    def test_fixture_sha256_pins(self):
        for version, digest in FIXTURE_SHA256.items():
            with self.subTest(version=version):
                self.assertEqual(hashlib.sha256(self.read_fixture(version)).hexdigest(), digest)

    def test_decode_v4_v5_v6_values(self):
        for version in SUPPORTED_VERSIONS:
            with self.subTest(version=version):
                cat = decode(self.read_fixture(version))
                self.assertEqual(cat.header.version, version)
                self.assertEqual(cat.header.flags, 3)
                self.assertTrue(cat.header.read_only)
                self.assertTrue(cat.header.has_custom_name)
                self.assertFalse(cat.header.is_procedural)
                self.assertEqual(cat.header.generation_seed, 42)
                self.assertEqual(cat.header.gen_params, (0.0,) * 8)
                expected_rotation = (0.0, 0.0, 0.0) if version == 4 else (10.0, 20.0, 30.0)
                self.assertEqual(cat.header.rotation, expected_rotation)
                self.assertEqual(cat.header.display_name, f"Minimal V{version}")
                self.assertEqual(cat.header.date, "2026-12-24T00:00:00Z")
                self.assertEqual(cat.star_count, 3)
                self.assertEqual(cat.hero_count, 1)
                self.assertEqual(cat.stars, fixtures.fixture_stars())

                s0, s1, s2 = cat.stars
                self.assertEqual(s0.source_id, SourceRecordId(CatalogOrigin.Hyg, 10001))
                self.assertFalse(s0.source_id.is_synthesized_zero_hip)
                self.assertEqual(s0.distance_pc, 10.0)
                self.assertEqual(s0.spectral_type, SpectralType.B)
                self.assertTrue(s0.is_hero)

                self.assertEqual(s1.source_id.value, ZERO_HIP_MARKER | 1)
                self.assertEqual(s1.source_id.origin, CatalogOrigin.Hyg)
                self.assertTrue(s1.source_id.is_synthesized_zero_hip)
                self.assertEqual(s1.source_id.to_legacy_hipparcos(), 0)
                self.assertIsNone(s1.distance_pc)
                self.assertFalse(s1.is_hero)

                self.assertEqual(s2.source_id.value, 20002)
                self.assertEqual(s2.spectral_type, SpectralType.Unknown)
                self.assertEqual(s2.distance_pc, 25.0)
                self.assertEqual(s2.apparent_magnitude, -0.75)


class MappingAndRoundTripTests(StrcTestCase):
    def test_source_record_id_helpers(self):
        neg = SourceRecordId.from_legacy(CatalogOrigin.Legacy, -1, 7)
        self.assertEqual(neg.value, 0xFFFFFFFF)
        self.assertEqual(neg.to_legacy_hipparcos(), -1)
        self.assertFalse(neg.is_synthesized_zero_hip)

        min_int = SourceRecordId.from_legacy(CatalogOrigin.Hyg, -2147483648, 0)
        self.assertEqual(min_int.value, 0x80000000)
        self.assertEqual(min_int.to_legacy_hipparcos(), -2147483648)

        z0 = SourceRecordId.from_legacy(CatalogOrigin.Hyg, 0, 0)
        z1 = SourceRecordId.from_legacy(CatalogOrigin.Hyg, 0, 1)
        self.assertEqual(z0.value, ZERO_HIP_MARKER)
        self.assertEqual(z1.value, ZERO_HIP_MARKER | 1)
        self.assertNotEqual(z0, z1)
        self.assertEqual(z0.to_legacy_hipparcos(), 0)

        with self.assertRaises(StrcFormatError):
            SourceRecordId.from_legacy(99, 1, 0)
        with self.assertRaises(StrcFormatError):
            SourceRecordId.from_legacy(CatalogOrigin.Hyg, 2147483648, 0)
        with self.assertRaises(StrcFormatError):
            SourceRecordId.from_legacy(CatalogOrigin.Hyg, 0, -1)

    def test_negative_zero_distance_maps_to_none(self):
        buf = bytearray(self.read_fixture(6))
        struct.pack_into("<f", buf, 256 + 4, -0.0)
        cat = decode(bytes(buf))
        self.assertIsNone(cat.stars[0].distance_pc)
        encoded = encode(cat)
        expected = bytearray(self.read_fixture(6))
        expected[256 + 4 : 256 + 8] = b"\x00\x00\x00\x00"
        self.assertEqual(encoded, bytes(expected))

    def test_v6_canonical_round_trip_byte_exact(self):
        v6 = self.read_fixture(6)
        cat = decode(v6)
        self.assertEqual(encode(cat), v6)
        self.assertEqual(encode(fixtures.fixture_catalog(6)), independent_expected_fixture_bytes(6))

    def test_encode_always_emits_v6_and_rebases_name_offset(self):
        for version in (4, 5):
            with self.subTest(source_version=version):
                decoded = decode(self.read_fixture(version))
                encoded = encode(decoded)
                self.assertEqual(struct.unpack_from("<H", encoded, 4)[0], 6)
                self.assertEqual(encoded[64:74], f"Minimal V{version}".encode("ascii"))
                self.assertEqual(encoded[128:148], b"2026-12-24T00:00:00Z")
                self.assertEqual(struct.unpack_from("<3f", encoded, 52), decoded.header.rotation)
                self.assertEqual(decode(encoded).stars, decoded.stars)
                self.assertEqual(decode(encoded).header.display_name, decoded.header.display_name)

    def test_procedural_and_readonly_flag_combinations(self):
        for flags, expected_ro, expected_custom, expected_proc, expected_origin in (
            (0, False, False, False, CatalogOrigin.Hyg),
            (1, True, False, False, CatalogOrigin.Hyg),
            (4, False, False, True, CatalogOrigin.Procedural),
            (7, True, True, True, CatalogOrigin.Procedural),
        ):
            with self.subTest(flags=flags):
                base = self.make_valid_catalog()
                cat = StrcCatalog(header=StrcHeader(flags=flags, display_name="Flags", date="2026-12-24"), stars=base.stars)
                data = encode(cat)
                decoded = decode(data)
                self.assertEqual(decoded.header.flags, flags)
                self.assertEqual(decoded.header.read_only, expected_ro)
                self.assertEqual(decoded.header.has_custom_name, expected_custom)
                self.assertEqual(decoded.header.is_procedural, expected_proc)
                self.assertEqual(decoded.stars[0].source_id.origin, expected_origin)
                self.assertEqual(encode(decoded), data)

    def test_multiple_zero_hip_rows_and_noncontiguous_ordinals(self):
        origin = CatalogOrigin.Hyg
        stars = (
            StarRecord(SourceRecordId.from_legacy(origin, 0, 0), None, 255, 0, (1.0, 0.0, 0.0), 1.0, (1.0, 1.0, 1.0), 5000.0),
            StarRecord(SourceRecordId.from_legacy(origin, 42, 1), 5.0, 4, 1, (0.0, 1.0, 0.0), 2.0, (0.75, 0.875, 1.0), 6000.0),
            StarRecord(SourceRecordId.from_legacy(origin, 0, 2), None, 255, 0, (0.0, 0.0, 1.0), 3.0, (1.0, 0.5, 0.5), 7000.0),
            StarRecord(SourceRecordId.from_legacy(origin, 0, 3), None, 7, 0, (0.0, 0.0, -1.0), 4.0, (0.5, 0.5, 0.5), 3000.0),
        )
        encoded = encode(StrcCatalog(header=StrcHeader(flags=1), stars=stars))
        for idx in (0, 2, 3):
            self.assertEqual(struct.unpack_from("<i", encoded, 256 + 48 * idx)[0], 0)
        self.assertEqual(struct.unpack_from("<i", encoded, 256 + 48)[0], 42)
        decoded = decode(encoded)
        self.assertEqual(decoded.stars, stars)
        values = [s.source_id.value for s in decoded.stars]
        self.assertEqual(len(set(values)), 4)
        for idx in (0, 2, 3):
            self.assertTrue(decoded.stars[idx].source_id.is_synthesized_zero_hip)
            self.assertEqual(decoded.stars[idx].source_id.value, ZERO_HIP_MARKER | idx)
            self.assertEqual(decoded.stars[idx].source_id.to_legacy_hipparcos(), 0)
        self.assertEqual(decoded.header.rotation, (0.0, 0.0, 0.0))
        self.assertEqual(decode(encode(decoded)), decoded)

    def test_non_ascii_display_name_round_trip(self):
        name = "Sternenfeld Ä"
        base = self.make_valid_catalog()
        cat = StrcCatalog(header=StrcHeader(display_name=name, date="2026-12-24T00:00:00Z"), stars=base.stars)
        data = encode(cat)
        encoded_name = name.encode("utf-8")
        self.assertEqual(data[64 : 64 + len(encoded_name)], encoded_name)
        self.assertEqual(decode(data).header.display_name, name)

    def test_duplicate_nonzero_raw_disk_hip_allowed_by_codec(self):
        buf = bytearray(self.read_fixture(6))
        struct.pack_into("<i", buf, 256 + 2 * 48, 10001)
        cat = decode(bytes(buf))
        self.assertEqual(cat.stars[0].source_id, cat.stars[2].source_id)
        self.assertEqual(cat.stars[0].source_id.value, 10001)

    def test_empty_catalog_round_trip(self):
        cat = StrcCatalog(header=StrcHeader(flags=1, display_name="Empty", date="2026-12-24T00:00:00Z"), stars=())
        data = encode(cat)
        self.assertEqual(len(data), 256)
        self.assertEqual(struct.unpack_from("<i", data, 8)[0], 0)
        self.assertEqual(struct.unpack_from("<i", data, 12)[0], 0)
        decoded = decode(data)
        self.assertEqual(decoded.star_count, 0)
        self.assertEqual(decoded.stars, ())
        self.assertEqual(encode(decoded), data)

    def test_hdr_color_and_full_angle_rotation_boundaries(self):
        star = StarRecord(
            source_id=SourceRecordId.from_legacy(CatalogOrigin.Hyg, 555, 0),
            distance_pc=0.001,
            spectral_type=255,
            flags=0,
            direction=(0.6, 0.8, 0.0),
            apparent_magnitude=-10.0,
            color=(4.5, 0.0, 1.5),
            temperature_k=100.0,
        )
        cat = StrcCatalog(header=StrcHeader(rotation=(360.0, 0.0, 360.0)), stars=(star,))
        decoded = decode(encode(cat))
        self.assertEqual(decoded.stars[0].color, (4.5, 0.0, 1.5))
        self.assertEqual(decoded.header.rotation, (360.0, 0.0, 360.0))

    def test_unit_direction_tolerance_boundary(self):
        base = self.make_valid_catalog()
        good_star = StarRecord(
            source_id=SourceRecordId.from_legacy(CatalogOrigin.Hyg, 77, 0),
            distance_pc=None,
            spectral_type=3,
            flags=0,
            direction=(1.00005, 0.0, 0.0),
            apparent_magnitude=1.0,
            color=(1.0, 1.0, 1.0),
            temperature_k=5000.0,
        )
        good = StrcCatalog(header=StrcHeader(), stars=(good_star,))
        self.assertEqual(len(decode(encode(good)).stars), 1)
        bad_star = dataclasses.replace(good_star, direction=(1.0002, 0.0, 0.0))
        with self.assertRaises(StrcFormatError) as ctx:
            encode(StrcCatalog(header=StrcHeader(), stars=(bad_star,)))
        self.assertEqual(ctx.exception.code, "non_unit_direction")


class NegativeDecodeTests(StrcTestCase):
    def test_non_bytes_input_rejected(self):
        for bad in ("bytes", None, 123, [1, 2, 3]):
            with self.subTest(value=bad):
                self.assertRejected(bad, "invalid_type", "data")

    def test_bad_magic(self):
        buf = bytearray(self.read_fixture(6))
        buf[0] ^= 0xFF
        self.assertRejected(bytes(buf), "bad_magic", "magic")

    def test_unsupported_versions(self):
        for version in (0, 1, 3, 7, 100, 65535):
            with self.subTest(version=version):
                buf = bytearray(self.read_fixture(6))
                struct.pack_into("<H", buf, 4, version)
                self.assertRejected(bytes(buf), "unsupported_version", "version")

    def test_negative_and_inconsistent_counts(self):
        buf = bytearray(self.read_fixture(6))
        struct.pack_into("<i", buf, 8, -1)
        self.assertRejected(bytes(buf), "invalid_count", "star_count")

        buf = bytearray(self.read_fixture(6))
        struct.pack_into("<i", buf, 12, -1)
        self.assertRejected(bytes(buf), "invalid_count", "hero_count")

        for bad_hero_count in (0, 2, 4, 100):
            with self.subTest(hero_count=bad_hero_count):
                buf = bytearray(self.read_fixture(6))
                struct.pack_into("<i", buf, 12, bad_hero_count)
                self.assertRejected(bytes(buf), "hero_count_mismatch", "hero_count")

        buf = bytearray(self.read_fixture(6))
        buf[256 + 12] = 0  # clear hero flag on record 0 without updating hero_count=1
        self.assertRejected(bytes(buf), "hero_count_mismatch", "hero_count")

    def test_truncation_and_trailing_bytes(self):
        data = self.read_fixture(6)
        for cut in (0, 4, 10, 255, 256, 303, 399):
            with self.subTest(cut=cut):
                self.assertRejected(data[:cut], "truncated", "file_size")
        for extra in (b"\x00", b"\x00" * 48, b"garbage"):
            with self.subTest(extra_len=len(extra)):
                self.assertRejected(data + extra, "trailing_bytes", "file_size")

    def test_huge_star_count_rejected_before_unpack(self):
        buf = bytearray(self.read_fixture(6))
        struct.pack_into("<i", buf, 8, 0x7FFFFFFF)
        self.assertRejected(bytes(buf), "truncated", "file_size")

    def test_header_flags_masks_per_version(self):
        for version in (4, 5, 6):
            for bad_bits in (0x8, 0x10, 0x8000):
                with self.subTest(version=version, bits=bad_bits):
                    buf = bytearray(self.read_fixture(version))
                    struct.pack_into("<H", buf, 6, 3 | bad_bits)
                    self.assertRejected(bytes(buf), "invalid_header_flags", "header.flags")
        for version in (4, 5):
            with self.subTest(procedural_in_version=version):
                buf = bytearray(self.read_fixture(version))
                struct.pack_into("<H", buf, 6, 3 | 4)
                self.assertRejected(bytes(buf), "invalid_header_flags", "header.flags")

    def test_invalid_star_flags(self):
        for bad_flags in (2, 4, 0x80000000, 0xFFFFFFFF):
            with self.subTest(flags=bad_flags):
                buf = bytearray(self.read_fixture(6))
                struct.pack_into("<I", buf, 256 + 12, bad_flags)
                self.assertRejected(bytes(buf), "invalid_flags", "stars[0].flags")

    def test_invalid_spectral_values(self):
        for bad_spec in (-1, 8, 254, 256, 0x7FFFFFFF):
            with self.subTest(spectral=bad_spec):
                buf = bytearray(self.read_fixture(6))
                struct.pack_into("<i", buf, 256 + 8, bad_spec)
                self.assertRejected(bytes(buf), "invalid_spectral", "stars[0].spectral_type")

    def test_non_finite_record_floats(self):
        record_base = 256
        for rel_offset, name in (
            (4, "distance"), (16, "dx"), (20, "dy"), (24, "dz"), (28, "mag"),
            (32, "r"), (36, "g"), (40, "b"), (44, "temp"),
        ):
            for bad_val in (float("nan"), float("inf"), float("-inf")):
                with self.subTest(field=name, value=bad_val):
                    buf = bytearray(self.read_fixture(6))
                    struct.pack_into("<f", buf, record_base + rel_offset, bad_val)
                    expected_code = "non_finite"
                    self.assertRejected(bytes(buf), expected_code, f"stars[0].{self._member_for(rel_offset)}")

    @staticmethod
    def _member_for(rel_offset):
        return {
            4: "distance_pc",
            16: "direction",
            20: "direction",
            24: "direction",
            28: "apparent_magnitude",
            32: "color",
            36: "color",
            40: "color",
            44: "temperature_k",
        }[rel_offset]

    def test_non_finite_header_floats(self):
        for offset in (20, 24, 48, 52, 56, 60):
            with self.subTest(offset=offset):
                buf = bytearray(self.read_fixture(6))
                struct.pack_into("<f", buf, offset, float("nan"))
                self.assertRejected(bytes(buf), "non_finite")

    def test_non_unit_directions(self):
        for direction in ((0.0, 0.0, 0.0), (2.0, 0.0, 0.0), (1.0, 1.0, 0.0)):
            with self.subTest(direction=direction):
                buf = bytearray(self.read_fixture(6))
                struct.pack_into("<3f", buf, 256 + 16, *direction)
                self.assertRejected(bytes(buf), "non_unit_direction", "stars[0].direction")

    def test_invalid_distances_temperatures_colors_rotations(self):
        buf = bytearray(self.read_fixture(6))
        struct.pack_into("<f", buf, 256 + 4, -1.0)
        self.assertRejected(bytes(buf), "invalid_distance", "stars[0].distance_pc")

        for bad_temp in (0.0, -100.0):
            buf = bytearray(self.read_fixture(6))
            struct.pack_into("<f", buf, 256 + 44, bad_temp)
            self.assertRejected(bytes(buf), "invalid_temperature", "stars[0].temperature_k")

        for rel in (32, 36, 40):
            buf = bytearray(self.read_fixture(6))
            struct.pack_into("<f", buf, 256 + rel, -0.01)
            self.assertRejected(bytes(buf), "invalid_color", "stars[0].color")

        for bad_rot in (-1.0, 360.5):
            for version in (5, 6):
                buf = bytearray(self.read_fixture(version))
                struct.pack_into("<f", buf, 52, bad_rot)
                self.assertRejected(bytes(buf), "invalid_rotation", "header.rotation")

    def test_invalid_utf8_all_versions_and_fields(self):
        for version in (4, 5, 6):
            name_offset = 52 if version == 4 else 64
            date_offset = 116 if version == 4 else 128
            for bad_bytes in (b"\xff", b"\xc3\x28", b"\xed\xa0\x80", b"\xc0\x80"):
                with self.subTest(version=version, kind="name", bad=bad_bytes):
                    buf = bytearray(self.read_fixture(version))
                    buf[name_offset : name_offset + len(bad_bytes)] = bad_bytes
                    self.assertRejected(bytes(buf), "invalid_utf8", "header.display_name")
                with self.subTest(version=version, kind="date", bad=bad_bytes):
                    buf = bytearray(self.read_fixture(version))
                    buf[date_offset : date_offset + len(bad_bytes)] = bad_bytes
                    self.assertRejected(bytes(buf), "invalid_utf8", "header.date")

        buf = bytearray(self.read_fixture(6))
        buf[64:67] = b"\xc3\x00\x00"  # 2-byte sequence interrupted by NUL at second byte
        self.assertRejected(bytes(buf), "invalid_utf8", "header.display_name")

    def test_full_width_non_nul_string_and_padding_after_nul(self):
        buf = bytearray(self.read_fixture(6))
        full_name = b"N" * 64
        buf[64:128] = full_name
        self.assertEqual(decode(bytes(buf)).header.display_name, full_name.decode("ascii"))

        buf = bytearray(self.read_fixture(6))
        buf[64:128] = b"AB\x00\xff\xff" + b"\x00" * 59
        self.assertEqual(decode(bytes(buf)).header.display_name, "AB")


class NegativeEncodeTests(StrcTestCase):
    def test_string_length_and_nul_rules_on_encode(self):
        base = self.make_valid_catalog()
        valid_31 = "é" * 31
        cat_ok = StrcCatalog(header=StrcHeader(display_name=valid_31, date="d" * 31), stars=base.stars)
        decoded = decode(encode(cat_ok))
        self.assertEqual(decoded.header.display_name, valid_31)
        self.assertEqual(decoded.header.date, "d" * 31)

        cases = (
            StrcHeader(display_name="a" * 64),
            StrcHeader(display_name="é" * 32),  # 64 UTF-8 bytes despite 32 chars
            StrcHeader(display_name="bad\x00name"),
            StrcHeader(date="d" * 32),
            StrcHeader(date="bad\x00date"),
        )
        for header in cases:
            with self.subTest(name=header.display_name[:10], date=header.date[:10]):
                with self.assertRaises(StrcFormatError) as ctx:
                    encode(StrcCatalog(header=header, stars=base.stars))
                self.assertEqual(ctx.exception.code, "invalid_string")

    def test_encode_validates_star_and_header_values(self):
        base = self.make_valid_catalog()
        bad_stars = (
            StarRecord(base.stars[0].source_id, -1.0, 1, 1, (1.0, 0.0, 0.0), 1.0, (1.0, 1.0, 1.0), 5000.0),
            StarRecord(base.stars[0].source_id, float("inf"), 1, 1, (1.0, 0.0, 0.0), 1.0, (1.0, 1.0, 1.0), 5000.0),
            StarRecord(base.stars[0].source_id, 5.0, 9, 1, (1.0, 0.0, 0.0), 1.0, (1.0, 1.0, 1.0), 5000.0),
            StarRecord(base.stars[0].source_id, 5.0, 1, 2, (1.0, 0.0, 0.0), 1.0, (1.0, 1.0, 1.0), 5000.0),
            StarRecord(base.stars[0].source_id, 5.0, 1, 1, (0.0, 0.0, 0.0), 1.0, (1.0, 1.0, 1.0), 5000.0),
            StarRecord(base.stars[0].source_id, 5.0, 1, 1, (1.0, 0.0, 0.0), float("nan"), (1.0, 1.0, 1.0), 5000.0),
            StarRecord(base.stars[0].source_id, 5.0, 1, 1, (1.0, 0.0, 0.0), 1.0, (-0.1, 1.0, 1.0), 5000.0),
            StarRecord(base.stars[0].source_id, 5.0, 1, 1, (1.0, 0.0, 0.0), 1.0, (1.0, 1.0, 1.0), 0.0),
        )
        for star in bad_stars:
            with self.subTest(star=star):
                with self.assertRaises(StrcFormatError):
                    encode(StrcCatalog(header=StrcHeader(), stars=(star,)))

        with self.assertRaises(StrcFormatError) as ctx:
            encode(StrcCatalog(header=StrcHeader(flags=0x8), stars=base.stars))
        self.assertEqual(ctx.exception.code, "invalid_header_flags")

        with self.assertRaises(StrcFormatError) as ctx:
            _encode_version(StrcCatalog(header=StrcHeader(version=5, flags=4), stars=base.stars), 5)
        self.assertEqual(ctx.exception.code, "invalid_header_flags")

        v4_nonzero_rot = StrcCatalog(header=StrcHeader(version=4, flags=0, rotation=(1.0, 0.0, 0.0)), stars=base.stars)
        with self.assertRaises(StrcFormatError) as ctx:
            _encode_version(v4_nonzero_rot, 4)
        self.assertEqual(ctx.exception.code, "invalid_rotation")

        with self.assertRaises(StrcFormatError) as ctx:
            _encode_version(StrcCatalog(header=StrcHeader(), stars=base.stars), 9)
        self.assertEqual(ctx.exception.code, "unsupported_version")

        with self.assertRaises(StrcFormatError) as ctx:
            encode(StrcCatalog(header=StrcHeader(gen_params=(0.0, 0.0)), stars=base.stars))
        self.assertEqual(ctx.exception.code, "invalid_field_count")


class FixtureGeneratorTests(StrcTestCase):
    def test_build_fixture_bytes_match_committed_and_independent_bytes(self):
        for version in (4, 5, 6):
            with self.subTest(version=version):
                built = fixtures.build_fixture_bytes(version)
                self.assertEqual(built, self.read_fixture(version))
                self.assertEqual(built, independent_expected_fixture_bytes(version))
                self.assertEqual(hashlib.sha256(built).hexdigest(), FIXTURE_SHA256[version])

    def test_regeneration_deterministic_across_processes_and_check_mode(self):
        with tempfile.TemporaryDirectory() as tmp:
            out_dir = Path(tmp) / "out"
            for _ in range(2):
                proc = subprocess.run(
                    [sys.executable, str(GENERATOR_SCRIPT), "--output-dir", str(out_dir)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    check=False,
                )
                self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            for version in (4, 5, 6):
                self.assertEqual((out_dir / FIXTURE_NAMES[version]).read_bytes(), self.read_fixture(version))

            check_proc = subprocess.run(
                [sys.executable, str(GENERATOR_SCRIPT), "--check"],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(check_proc.returncode, 0, check_proc.stdout + check_proc.stderr)
            self.assertEqual(check_proc.stdout.count("status=OK"), 3)

    def test_codec_exports_and_flag_helpers(self):
        self.assertEqual(SUPPORTED_VERSIONS, (4, 5, 6))
        self.assertEqual(EXPORT_VERSION, 6)
        self.assertEqual(int(SpectralType.O), 0)
        self.assertEqual(int(SpectralType.L), 7)
        self.assertEqual(int(SpectralType.Unknown), 255)
        self.assertEqual(int(CatalogOrigin.Procedural), 2)
        self.assertEqual(int(StarFlags.Hero), FLAG_IS_HERO)
        self.assertEqual(int(StarFlags.None_), 0)
        header = StrcHeader(flags=HEADER_FLAG_READ_ONLY | HEADER_FLAG_IS_PROCEDURAL)
        self.assertTrue(header.read_only)
        self.assertFalse(header.has_custom_name)
        self.assertTrue(header.is_procedural)


if __name__ == "__main__":
    unittest.main()
