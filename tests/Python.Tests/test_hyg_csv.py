import math
from pathlib import Path
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DIR = REPO_ROOT / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from thestars.catalog_format import (
    ZERO_HIP_MARKER,
    CatalogOrigin,
    SpectralType,
    StarFlags,
    StrcCatalog,
    StrcHeader,
    decode,
    encode,
)
from thestars.hyg_csv import (
    REQUIRED_COLUMNS,
    HygCsvError,
    HygCsvReader,
    HygSourceRow,
    HygStarTransform,
    transform_hyg_csv,
)

FIXTURE_PATH = REPO_ROOT / "tests" / "data" / "synthetic_stars.csv"


def write_csv(path, rows, header=None, newline="\n"):
    cols = list(header) if header is not None else list(REQUIRED_COLUMNS)
    lines = [",".join(cols)]
    for row in rows:
        lines.append(",".join(str(row.get(c, "")) for c in cols))
    path.write_text(newline.join(lines) + newline, encoding="utf-8", newline="")


class HygTestCase(unittest.TestCase):
    def setUp(self):
        ctx = tempfile.TemporaryDirectory()
        self.addCleanup(ctx.cleanup)
        self.tmp_dir = Path(ctx.name)
        self._counter = 0

    def temp_path(self, name="case.csv"):
        self._counter += 1
        return self.tmp_dir / f"{self._counter}_{name}"

    def base_fields(self, **overrides):
        fields = {
            "id": "1",
            "hip": "123",
            "x": "1",
            "y": "2",
            "z": "2",
            "mag": "4.0",
            "ci": "0.5",
            "dist": "10.0",
            "proper": "",
            "spect": "G2V",
        }
        fields.update(overrides)
        return fields

    def source_row(self, row_index=0, line=2, **overrides):
        return HygSourceRow(line=line, row_index=row_index, fields=self.base_fields(**overrides))


class SyntheticFixtureTests(HygTestCase):
    def test_fixture_exists_and_is_synthetic_labeled(self):
        self.assertTrue(FIXTURE_PATH.is_file())
        text = FIXTURE_PATH.read_text(encoding="utf-8")
        self.assertIn("Synth", text)
        self.assertTrue(text.endswith("\n"))

    def test_lenient_counts_and_structured_diagnostics(self):
        result = transform_hyg_csv(FIXTURE_PATH)
        self.assertEqual(result.total_count, 10)
        self.assertEqual(result.accepted_count, 4)
        self.assertEqual(result.filtered_count, 2)
        self.assertEqual(result.rejected_count, 4)
        self.assertEqual(
            result.total_count,
            result.accepted_count + result.filtered_count + result.rejected_count,
        )
        self.assertEqual(len(result.stars), 4)
        self.assertEqual(len(result.diagnostics), 4)
        self.assertEqual([d.line for d in result.diagnostics], [8, 9, 10, 11])
        self.assertEqual([d.field for d in result.diagnostics], ["dist", "position", "x", "mag"])
        self.assertEqual(
            [d.code for d in result.diagnostics],
            ["negative_distance", "zero_position", "non_finite", "invalid_number"],
        )
        for diag in result.diagnostics:
            self.assertTrue(diag.message)
        self.assertEqual(result.hero_count, 2)

    def test_c11_does_not_sort_stars(self):
        result = transform_hyg_csv(FIXTURE_PATH)
        self.assertEqual([s.apparent_magnitude for s in result.stars], [2.5, 3.0, 4.5, 0.5])

    def test_golden_star_fields_and_mappings(self):
        result = transform_hyg_csv(FIXTURE_PATH)
        s0, s1, s2, s3 = result.stars

        self.assertEqual(s0.source_id.origin, CatalogOrigin.Hyg)
        self.assertEqual(s0.source_id.value, 11)
        self.assertEqual(s0.source_id.to_legacy_hipparcos(), 11)
        self.assertEqual(s0.distance_pc, 12.5)
        self.assertEqual(s0.spectral_type, int(SpectralType.G))
        self.assertEqual(s0.flags, int(StarFlags.Hero))
        self.assertTrue(s0.is_hero)
        self.assertEqual(s0.direction, (1.0, 0.0, 0.0))
        self.assertEqual(s0.apparent_magnitude, 2.5)  # mag, not absmag (-3.0)
        self.assertAlmostEqual(s0.temperature_k, 5778.423731066208, places=9)

        self.assertEqual(s1.source_id.value, ZERO_HIP_MARKER | 1)
        self.assertTrue(s1.source_id.is_synthesized_zero_hip)
        self.assertEqual(s1.source_id.to_legacy_hipparcos(), 0)
        self.assertEqual(s1.direction, (0.0, -1.0, 0.0))
        self.assertEqual(s1.temperature_k, 5778.0)
        self.assertEqual(s1.distance_pc, 15.0)
        self.assertEqual(s1.spectral_type, int(SpectralType.B))
        self.assertEqual(s1.flags, 0)

        self.assertEqual(s2.source_id.value, 22)
        self.assertIsNone(s2.distance_pc)  # dist "abc" fallback
        self.assertEqual(s2.apparent_magnitude, 4.5)
        self.assertEqual(s2.direction, (0.0, 0.0, 1.0))
        self.assertEqual(s2.spectral_type, int(SpectralType.A))

        self.assertEqual(s3.source_id.value, ZERO_HIP_MARKER | 4)
        self.assertEqual(s3.flags, int(StarFlags.Hero))
        self.assertEqual(s3.spectral_type, int(SpectralType.M))
        self.assertEqual(s3.distance_pc, 8.25)
        self.assertAlmostEqual(s3.direction[0], 1.0 / 3.0, places=15)
        self.assertAlmostEqual(s3.direction[1], -2.0 / 3.0, places=15)
        self.assertAlmostEqual(s3.direction[2], 2.0 / 3.0, places=15)
        for star in result.stars:
            length = math.sqrt(sum(c * c for c in star.direction))
            self.assertAlmostEqual(length, 1.0, places=12)

    def test_stars_pass_c07_checked_codec(self):
        result = transform_hyg_csv(FIXTURE_PATH)
        catalog = StrcCatalog(
            header=StrcHeader(flags=1, display_name="Synthetic Test", date="2026-12-24T00:00:00Z"),
            stars=result.stars,
        )
        decoded = decode(encode(catalog))
        self.assertEqual(decoded.star_count, 4)
        self.assertEqual(decoded.hero_count, result.hero_count)
        self.assertEqual(decoded.header.display_name, "Synthetic Test")

    def test_strict_mode_raises_first_invalid_row(self):
        with self.assertRaises(HygCsvError) as ctx:
            transform_hyg_csv(FIXTURE_PATH, strict=True)
        self.assertEqual(ctx.exception.line, 8)
        self.assertEqual(ctx.exception.field, "dist")
        self.assertEqual(ctx.exception.code, "negative_distance")


class FilterAndStrictTests(HygTestCase):
    def test_domain_filters_never_raise_in_strict_mode(self):
        path = self.temp_path()
        header = list(REQUIRED_COLUMNS)
        rows = [
            {"id": "0", "hip": "", "x": "5e-06", "y": "0", "z": "0", "mag": "-26.7", "ci": "", "dist": "0", "proper": "Sol", "spect": "G2"},
            {"id": "1", "hip": "5", "x": "bad_pos", "y": "0", "z": "1", "mag": "bad", "ci": "", "dist": "100000", "proper": "", "spect": "G"},
            {"id": "2", "hip": "6", "x": "1", "y": "0", "z": "0", "mag": "3", "ci": "0.5", "dist": "10", "proper": "StarName", "spect": "A"},
        ]
        write_csv(path, rows, header)
        result = transform_hyg_csv(path, strict=True)
        self.assertEqual(result.accepted_count, 1)
        self.assertEqual(result.filtered_count, 2)
        self.assertEqual(result.rejected_count, 0)
        self.assertEqual(result.total_count, 3)
        self.assertEqual(result.diagnostics, ())
        self.assertEqual(result.stars[0].source_id.value, 6)

    def test_strict_stops_at_first_invalid_and_lenient_continues(self):
        path = self.temp_path()
        rows = [
            {"id": "1", "hip": "1", "x": "1", "y": "0", "z": "0", "mag": "1", "ci": "0.5", "dist": "10", "proper": "", "spect": "A"},
            {"id": "2", "hip": "2", "x": "1", "y": "0", "z": "0", "mag": "bad", "ci": "0.5", "dist": "10", "proper": "", "spect": "A"},
            {"id": "3", "hip": "3", "x": "0", "y": "0", "z": "0", "mag": "1", "ci": "0.5", "dist": "10", "proper": "", "spect": "A"},
            {"id": "4", "hip": "4", "x": "1", "y": "0", "z": "0", "mag": "2", "ci": "0.5", "dist": "10", "proper": "N", "spect": "F"},
        ]
        write_csv(path, rows)
        lenient = transform_hyg_csv(path, strict=False)
        self.assertEqual(lenient.accepted_count, 2)
        self.assertEqual(lenient.rejected_count, 2)
        self.assertEqual(lenient.filtered_count, 0)
        self.assertEqual([d.line for d in lenient.diagnostics], [3, 4])
        self.assertEqual([d.code for d in lenient.diagnostics], ["invalid_number", "zero_position"])

        with self.assertRaises(HygCsvError) as ctx:
            transform_hyg_csv(path, strict=True)
        self.assertEqual(ctx.exception.line, 3)
        self.assertEqual(ctx.exception.field, "mag")
        self.assertEqual(ctx.exception.code, "invalid_number")

    def test_zero_accepted_returns_result_not_exception(self):
        path = self.temp_path()
        rows = [
            {"id": "1", "hip": "", "x": "0", "y": "0", "z": "0", "mag": "1", "ci": "", "dist": "1", "proper": "Sol", "spect": "G"},
            {"id": "2", "hip": "9", "x": "1", "y": "0", "z": "0", "mag": "1", "ci": "", "dist": "250000", "proper": "", "spect": "G"},
        ]
        write_csv(path, rows)
        for strict in (False, True):
            with self.subTest(strict=strict):
                res = transform_hyg_csv(path, strict=strict)
                self.assertEqual(res.accepted_count, 0)
                self.assertEqual(res.filtered_count, 2)
                self.assertEqual(res.stars, ())

        path_bad = self.temp_path()
        write_csv(path_bad, [rows[0] | {"proper": "", "x": "bad"}])
        res_bad = transform_hyg_csv(path_bad, strict=False)
        self.assertEqual(res_bad.accepted_count, 0)
        self.assertEqual(res_bad.rejected_count, 1)

        header_only = self.temp_path()
        write_csv(header_only, [])
        res_empty = transform_hyg_csv(header_only)
        self.assertEqual(res_empty.total_count, 0)
        self.assertEqual(res_empty.accepted_count, 0)


class SchemaUtf8AndLineTests(HygTestCase):
    def test_all_required_columns_enforced(self):
        self.assertEqual(
            REQUIRED_COLUMNS,
            ("id", "hip", "x", "y", "z", "mag", "ci", "dist", "proper", "spect"),
        )
        for missing_col in REQUIRED_COLUMNS:
            header = [c for c in REQUIRED_COLUMNS if c != missing_col]
            path = self.temp_path()
            write_csv(path, [], header=header)
            for strict in (False, True):
                with self.subTest(column=missing_col, strict=strict):
                    with self.assertRaises(HygCsvError) as ctx:
                        transform_hyg_csv(path, strict=strict)
                    self.assertEqual(ctx.exception.code, "missing_columns")
                    self.assertEqual(ctx.exception.field, missing_col)
                    self.assertEqual(ctx.exception.line, 1)

        empty_file = self.temp_path()
        empty_file.write_bytes(b"")
        with self.assertRaises(HygCsvError) as ctx:
            transform_hyg_csv(empty_file)
        self.assertEqual(ctx.exception.code, "missing_columns")
        self.assertEqual(ctx.exception.field, "id")

    def test_extra_columns_and_short_rows(self):
        path = self.temp_path()
        path.write_text(
            "extra," + ",".join(REQUIRED_COLUMNS) + "\n"
            "x,1,123,1,0,0,3,0.5,10,,G\n"
            "short,1,124,1,0,0\n",
            encoding="utf-8",
        )
        res = transform_hyg_csv(path)
        self.assertEqual(res.accepted_count, 1)
        self.assertEqual(res.rejected_count, 1)
        self.assertEqual(res.diagnostics[0].field, "mag")
        self.assertEqual(res.diagnostics[0].line, 3)

    def test_utf8_and_crlf_input(self):
        path = self.temp_path()
        raw = (
            "id,hip,x,y,z,mag,ci,dist,proper,spect\r\n"
            "1,10,0,1,0,-1.5,0.4,5.0,Étoile✨,M2\r\n"
            "2,11,0,-1,0,2.0,0.6,7.0,,G2\r\n"
        ).encode("utf-8")
        path.write_bytes(raw)
        res = transform_hyg_csv(path)
        self.assertEqual(res.accepted_count, 2)
        self.assertEqual(res.stars[0].flags, 1)
        self.assertEqual(res.stars[1].flags, 0)
        self.assertEqual(res.stars[1].direction, (0.0, 1.0, 0.0))

    def test_invalid_utf8_raises_checked_error(self):
        path = self.temp_path()
        path.write_bytes(b"id,hip,x,y,z,mag,ci,dist,proper,spect\n1,10,1,0,0,3,0.5,10,Syn\xff,G\n")
        with self.assertRaises(HygCsvError) as ctx:
            transform_hyg_csv(path)
        self.assertEqual(ctx.exception.code, "invalid_utf8")

    def test_physical_lines_after_blank_lines_and_multiline_record(self):
        path = self.temp_path()
        cols = list(REQUIRED_COLUMNS)
        lines = [
            ",".join(cols),
            "1,10,1,0,0,3,0.5,10,,G",
            "",
            "2,11,0,1,0,badmag,0.5,10,,G",
            '3,12,0,0,1,3,0.5,10,"Synth\nMulti",G',
        ]
        path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="")
        rows = HygCsvReader(path).read_rows()
        self.assertEqual(len(rows), 3)
        self.assertEqual([(r.row_index, r.line) for r in rows], [(0, 2), (1, 4), (2, 6)])
        self.assertEqual(rows[2].fields["proper"], "Synth\nMulti")

        res = transform_hyg_csv(path)
        self.assertEqual(res.accepted_count, 2)
        self.assertEqual(res.rejected_count, 1)
        self.assertEqual(res.diagnostics[0].line, 4)
        self.assertEqual(res.stars[1].flags, 1)

    def test_file_errors_propagate(self):
        missing = self.temp_path("does_not_exist.csv")
        with self.assertRaises(FileNotFoundError):
            transform_hyg_csv(missing)


class RowFieldRuleTests(HygTestCase):
    def test_distance_mapping_rules(self):
        transform = HygStarTransform()
        for raw, expected in (
            ("", None),
            ("   ", None),
            ("abc", None),
            ("nan", None),
            ("inf", None),
            ("-inf", None),
            ("0", None),
            ("-0.0", None),
            ("0.5", 0.5),
            ("99999.5", 99999.5),
        ):
            with self.subTest(dist=raw):
                star = transform.transform_row(self.source_row(dist=raw))
                self.assertIsNotNone(star)
                if expected is None:
                    self.assertIsNone(star.distance_pc)
                else:
                    self.assertEqual(star.distance_pc, expected)

        for raw in ("99999.999",):
            with self.subTest(parallax=raw):
                self.assertIsNotNone(transform.transform_row(self.source_row(dist=raw)))

        for raw in ("-0.01", "-100"):
            with self.subTest(neg=raw):
                with self.assertRaises(HygCsvError) as ctx:
                    transform.transform_row(self.source_row(dist=raw))
                self.assertEqual(ctx.exception.code, "negative_distance")
                self.assertEqual(ctx.exception.field, "dist")

        self.assertIsNone(transform.transform_row(self.source_row(dist="100000")))
        self.assertIsNone(transform.transform_row(self.source_row(dist="1e9")))

    def test_hip_rules_and_source_row_ordinal(self):
        transform = HygStarTransform()
        for raw in ("", "   ", "0", "abc", "12.5", "999999999999"):
            with self.subTest(hip=raw):
                star = transform.transform_row(self.source_row(row_index=37, hip=raw))
                self.assertEqual(star.source_id.origin, CatalogOrigin.Hyg)
                self.assertEqual(star.source_id.value, ZERO_HIP_MARKER | 37)
                self.assertEqual(star.source_id.to_legacy_hipparcos(), 0)

        star_nonzero = transform.transform_row(self.source_row(row_index=9, hip="  4321  "))
        self.assertEqual(star_nonzero.source_id.value, 4321)
        self.assertFalse(star_nonzero.source_id.is_synthesized_zero_hip)

        star_neg = transform.transform_row(self.source_row(row_index=3, hip="-1"))
        self.assertEqual(star_neg.source_id.value, 0xFFFFFFFF)
        self.assertEqual(star_neg.source_id.to_legacy_hipparcos(), -1)

    def test_position_threshold_and_nonfinite_mag(self):
        transform = HygStarTransform()
        self.assertIsNotNone(transform.transform_row(self.source_row(x="0.0002", y="0", z="0")))
        for kwargs in (
            {"x": "0.00009", "y": "-0.00009", "z": "0"},
            {"x": "0", "y": "0", "z": "0"},
        ):
            with self.assertRaises(HygCsvError) as ctx:
                transform.transform_row(self.source_row(**kwargs))
            self.assertEqual(ctx.exception.code, "zero_position")

        for field, code in (
            ("x", "non_finite"), ("y", "non_finite"), ("z", "non_finite"), ("mag", "non_finite"),
        ):
            with self.subTest(field=field):
                with self.assertRaises(HygCsvError) as ctx:
                    transform.transform_row(self.source_row(**{field: "nan"}))
                self.assertEqual(ctx.exception.code, code)
                self.assertEqual(ctx.exception.field, field)

        for field, code in (("x", "missing_number"), ("mag", "missing_number"), ("mag", "invalid_number")):
            value = "" if code == "missing_number" else "not-a-number"
            with self.subTest(field=field, code=code):
                with self.assertRaises(HygCsvError) as ctx:
                    transform.transform_row(self.source_row(**{field: value}))
                self.assertEqual(ctx.exception.code, code)

        star = transform.transform_row(self.source_row(mag="-5.25", absmag="99"))
        self.assertEqual(star.apparent_magnitude, -5.25)

    def test_ci_fallback_and_spectral_unknown_in_rows(self):
        transform = HygStarTransform()
        for ci in ("", "bad", "nan"):
            star = transform.transform_row(self.source_row(ci=ci))
            self.assertEqual(star.temperature_k, 5778.0)
        star = transform.transform_row(self.source_row(spect="C9", proper="  Named Star  "))
        self.assertEqual(star.spectral_type, 255)
        self.assertEqual(star.flags, int(StarFlags.Hero))
        self.assertIsNotNone(star.color)
        self.assertTrue(all(0.0 <= c <= 1.0 for c in star.color))

    def test_proper_sol_strip_and_case(self):
        transform = HygStarTransform()
        self.assertIsNone(transform.transform_row(self.source_row(proper="  Sol  ")))
        self.assertIsNotNone(transform.transform_row(self.source_row(proper="sol")))
        star = transform.transform_row(self.source_row(proper="sol"))
        self.assertEqual(star.flags, 1)


if __name__ == "__main__":
    unittest.main()
