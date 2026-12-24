import contextlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DIR = REPO_ROOT / "tools"
for entry in (str(TOOLS_DIR), str(Path(__file__).resolve().parent)):
    if entry not in sys.path:
        sys.path.insert(0, entry)

import build_real_sky
from convert_hyg import ConversionError
from thestars.catalog_format import decode
from thestars.reports import ConversionReport

REAL_SKY_PATH = REPO_ROOT / "assets" / "catalogs" / "RealSky.bin"
HEADER = "id,hip,x,y,z,mag,ci,dist,proper,spect\n"


def synthetic_csv_text() -> str:
    return (
        HEADER
        + "1,101,1,0,0,3.0,0.5,10.0,SynthOne,G2V\n"
        + "2,,0,1,0,1.0,0.6,20.0,,B1V\n"
        + "3,103,0,0,1,2.0,0.4,30.0,SynthThree,M2V\n"
        + "4,104,0,0,0,9.0,0.4,10.0,,A0V\n"  # rejected invalid zero position in lenient mode
        + "5,105,1,1,1,9.0,0.4,500000,SolSkip,G0V\n"  # filtered parallax
    )


class BuilderSyntheticTests(unittest.TestCase):
    def setUp(self):
        ctx = tempfile.TemporaryDirectory()
        self.addCleanup(ctx.cleanup)
        self.tmp_dir = Path(ctx.name)
        self.src = self.tmp_dir / "synthetic.csv"
        self.src.write_text(synthetic_csv_text(), encoding="utf-8", newline="")

    def test_build_function_metadata_on_synthetic_rows_and_determinism(self):
        out_a = self.tmp_dir / "a.bin"
        out_b = self.tmp_dir / "b.bin"
        report = build_real_sky.build_real_sky(self.src, out_a)
        self.assertIsInstance(report, ConversionReport)
        self.assertEqual(report.accepted_count, 3)
        self.assertEqual(report.filtered_count, 1)
        self.assertEqual(report.rejected_count, 1)
        self.assertEqual(report.written_count, 3)
        self.assertEqual(report.hero_count, 2)

        cat = decode(out_a.read_bytes())
        self.assertEqual(cat.header.version, 6)
        self.assertEqual(cat.header.flags, 3)
        self.assertTrue(cat.header.read_only)
        self.assertTrue(cat.header.has_custom_name)
        self.assertFalse(cat.header.is_procedural)
        self.assertEqual(cat.header.display_name, build_real_sky.DISPLAY_NAME)
        self.assertEqual(cat.header.date, build_real_sky.DATE)
        self.assertAlmostEqual(cat.header.rotation[0], 290.0, delta=1e-5)
        self.assertAlmostEqual(cat.header.rotation[1], 0.0, delta=1e-5)
        self.assertAlmostEqual(cat.header.rotation[2], 23.33, delta=1e-5)
        self.assertEqual(cat.header.generation_seed, 42)
        self.assertEqual(cat.header.gen_params, (0.0,) * 8)
        self.assertEqual(cat.star_count, 3)
        self.assertEqual([s.apparent_magnitude for s in cat.stars], [1.0, 2.0, 3.0])

        build_real_sky.build_real_sky(self.src, out_b)
        self.assertEqual(out_a.read_bytes(), out_b.read_bytes())

    def test_overwrite_guard_and_overwrite_flag(self):
        out = self.tmp_dir / "guarded.bin"
        build_real_sky.build_real_sky(self.src, out)
        first = out.read_bytes()

        with self.assertRaises(ConversionError) as ctx:
            build_real_sky.build_real_sky(self.src, out, overwrite=False)
        self.assertEqual(getattr(ctx.exception, "code", None), "output_exists")
        self.assertEqual(out.read_bytes(), first)

        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            rc = build_real_sky.main(["--input", str(self.src), "--output", str(out), "--overwrite"])
        self.assertEqual(rc, 0)
        self.assertEqual(out.read_bytes(), first)

    def test_delegates_to_c12_without_binary_edits(self):
        sentinel = ConversionReport(
            input_path=Path("in.csv"),
            output_path=Path("out.bin"),
            total_count=0,
            accepted_count=0,
            filtered_count=0,
            rejected_count=0,
            written_count=0,
            hero_count=0,
            limit=0,
            bytes_written=0,
            diagnostics=(),
        )
        with mock.patch.object(build_real_sky, "convert_hyg_catalog", return_value=sentinel) as mocked:
            result = build_real_sky.build_real_sky("in.csv", "out.bin", overwrite=True)
        self.assertIs(result, sentinel)
        mocked.assert_called_once_with(
            input_path="in.csv",
            output_path="out.bin",
            display_name="HYG v42 Full Catalog (Real Sky)",
            limit=0,
            strict=False,
            overwrite=True,
            rotation=(290.0, 0.0, 23.33),
            date="2026-12-24T00:00:00Z",
        )

    def test_cli_errors_and_approved_constants(self):
        self.assertEqual(build_real_sky.DISPLAY_NAME, "HYG v42 Full Catalog (Real Sky)")
        self.assertEqual(build_real_sky.ROTATION, (290.0, 0.0, 23.33))
        self.assertEqual(build_real_sky.DATE, "2026-12-24T00:00:00Z")

        with contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as ctx:
                build_real_sky.main(["--input", str(self.src)])
        self.assertEqual(ctx.exception.code, 2)

        bad_src = self.tmp_dir / "bad.csv"
        bad_src.write_text("id,hip\n1,2\n", encoding="utf-8")
        with contextlib.redirect_stderr(io.StringIO()):
            rc_bad = build_real_sky.main(["--input", str(bad_src), "--output", str(self.tmp_dir / "bad_out.bin")])
        self.assertEqual(rc_bad, 1)
        self.assertFalse((self.tmp_dir / "bad_out.bin").exists())


class CommittedRealSkyAssetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = REAL_SKY_PATH.read_bytes()
        cls.catalog = decode(cls.raw)

    def test_file_size_and_gitkeep_removed(self):
        self.assertTrue(REAL_SKY_PATH.is_file())
        self.assertEqual(len(self.raw), 5_251_456)
        self.assertEqual(len(self.raw), 256 + 48 * 109_400)
        self.assertFalse((REPO_ROOT / "assets" / "catalogs" / ".gitkeep").exists())

    def test_header_metadata_and_counts(self):
        h = self.catalog.header
        self.assertEqual(h.version, 6)
        self.assertEqual(h.flags, 3)
        self.assertTrue(h.read_only)
        self.assertTrue(h.has_custom_name)
        self.assertFalse(h.is_procedural)
        self.assertEqual(h.generation_seed, 42)
        self.assertEqual(h.gen_params, (0.0,) * 8)
        self.assertEqual(h.display_name, "HYG v42 Full Catalog (Real Sky)")
        self.assertEqual(h.date, "2026-12-24T00:00:00Z")
        self.assertAlmostEqual(h.rotation[0], 290.0, delta=1e-5)
        self.assertAlmostEqual(h.rotation[1], 0.0, delta=1e-5)
        self.assertAlmostEqual(h.rotation[2], 23.33, delta=1e-5)
        self.assertEqual(self.catalog.star_count, 109_400)
        self.assertEqual(self.catalog.hero_count, 492)

    def test_unique_source_ids_and_sorted_order(self):
        ids = {star.source_id for star in self.catalog.stars}
        self.assertEqual(len(ids), 109_400)
        mags = [star.apparent_magnitude for star in self.catalog.stars]
        for prev, curr in zip(mags, mags[1:]):
            self.assertLessEqual(prev, curr)

    def test_reencode_preserves_payload_bytes(self):
        from thestars.catalog_format import encode

        reencoded = encode(self.catalog)
        self.assertEqual(reencoded[256:], self.raw[256:])


if __name__ == "__main__":
    unittest.main()
