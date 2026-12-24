import collections
import contextlib
import csv
import gzip
import hashlib
import io
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DIR = REPO_ROOT / "tools"
for entry in (str(TOOLS_DIR), str(Path(__file__).resolve().parent)):
    if entry not in sys.path:
        sys.path.insert(0, entry)

import build_expanded_sky
from convert_hyg import ConversionError, convert_hyg_catalog
from thestars.catalog_format import decode
from thestars.hyg_csv import HygCsvError, HygCsvReader, transform_hyg_csv
from thestars.reports import ConversionReport

ASSETS_DATA = REPO_ROOT / "assets" / "data"
ASSETS_CATALOGS = REPO_ROOT / "assets" / "catalogs"
COMMITTED_GZ = ASSETS_DATA / "hyg_v42_tycho2_400k.csv.gz"
NOTICE_PATH = ASSETS_DATA / "hyg_v42_tycho2_NOTICE.txt"
README_NOTICE_PATH = ASSETS_DATA / "Tycho2_ReadMe.txt"
CONVERT_SCRIPT = TOOLS_DIR / "convert_hyg.py"

EXPANDED_HEADERS = (
    "id,hip,ra,dec,dist,mag,spect,ci,x,y,z,proper,source,tyc,BTmag,VTmag\n"
)

GZ_SHA256_PIN = "8d12213903a56401230b0791805b2559d885929268484f3950e07b030acc2ebe"
NOTICE_SHA256_PIN = "656ba94a14975e951c9dd56798bb284f546ac977a5c7c8a11a39a70e468615d5"
README_NOTICE_SHA256_PIN = "c250e35676f39972e445ebe90f213baa102badecabbce993813655364ba62d18"

BIN_SHA256_PINS = {
    "hyg_v42_tycho2_250k.bin": "4612ecadaec80732153d1873e79843b4500627bbfc16a648c1c8da8d5109caee",
    "hyg_v42_tycho2_400k.bin": "82d4e3535d07d7aa46d205388a6a2a2bb895425f7c01577c5a7c7c29fc5a9c96",
}


def sample_rows(newline="\n"):
    lines = [
        EXPANDED_HEADERS.rstrip("\n"),
        "1,10,1,2,20,3.5,G2V,0.5,1,0,0,,HYG v42,,,",
        "2,,1,2,15,3.0,A1V,0.4,0,1,0,,HYG v42,,,",
        "3,0,3,4,,4.16,,-0.17,1,2,2,,Tycho-2 (I/259/tyc2),TYC 1-2-3,4.1,4.2",
        "4,,5,6,,6.5,,0.8,0,2,1,,Tycho-2 (I/259/tyc2),TYC 4-5-6,,8.9",
        "5,,7,8,,9.0,,0.5,1,1,1,,Tycho-2 (I/259/tyc2),TYC 7-8-9,9.1,9.2",
    ]
    return newline.join(lines) + newline


class GzipReaderTests(unittest.TestCase):
    def setUp(self):
        ctx = tempfile.TemporaryDirectory()
        self.addCleanup(ctx.cleanup)
        self.tmp_dir = Path(ctx.name)

    def test_lf_and_crlf_plain_vs_gzip_equivalence(self):
        for newline in ("\n", "\r\n"):
            with self.subTest(newline=repr(newline)):
                text = sample_rows(newline=newline)
                p_csv = self.tmp_dir / f"plain_{len(newline)}.csv"
                p_gz = self.tmp_dir / f"packed_{len(newline)}.csv.gz"
                p_csv.write_bytes(text.encode("utf-8"))
                p_gz.write_bytes(gzip.compress(text.encode("utf-8"), mtime=0))

                r_csv = transform_hyg_csv(p_csv)
                r_gz = transform_hyg_csv(p_gz)
                self.assertEqual(r_gz, r_csv)
                self.assertEqual(HygCsvReader(p_gz).read_rows(), HygCsvReader(p_csv).read_rows())

                out_csv = self.tmp_dir / f"from_csv_{len(newline)}.bin"
                out_gz = self.tmp_dir / f"from_gz_{len(newline)}.bin"
                convert_hyg_catalog(p_csv, out_csv)
                convert_hyg_catalog(p_gz, out_gz)
                self.assertEqual(out_gz.read_bytes(), out_csv.read_bytes())

    def test_uppercase_csv_gz_suffix_and_tyc_fields_preserved(self):
        p_gz = self.tmp_dir / "UPPER.CSV.GZ"
        p_gz.write_bytes(gzip.compress(sample_rows().encode("utf-8"), mtime=0))
        res = transform_hyg_csv(p_gz)
        self.assertEqual(res.accepted_count, 5)
        with gzip.open(p_gz, mode="rt", encoding="utf-8", newline="") as handle:
            rows = list(csv.DictReader(handle))
        self.assertEqual(rows[2]["tyc"], "TYC 1-2-3")
        self.assertEqual(rows[2]["BTmag"], "4.1")
        self.assertEqual(rows[2]["VTmag"], "4.2")
        self.assertIsNone(res.stars[2].distance_pc)

    def test_corrupt_and_truncated_gzip_fail_cleanly_without_traceback(self):
        raw = sample_rows().encode("utf-8")
        valid_gz = gzip.compress(raw, mtime=0)

        truncated = self.tmp_dir / "trunc.csv.gz"
        truncated.write_bytes(valid_gz[:-8])
        with self.assertRaises(HygCsvError) as ctx:
            HygCsvReader(truncated).read_rows()
        self.assertEqual(ctx.exception.code, "invalid_gzip")

        half_truncated = self.tmp_dir / "half_trunc.csv.gz"
        half_truncated.write_bytes(valid_gz[: len(valid_gz) // 2])

        corrupt = self.tmp_dir / "corrupt.csv.gz"
        bad_stream = bytearray(valid_gz)
        for i in range(20, min(60, len(bad_stream))):
            bad_stream[i] ^= 0xFF
        corrupt.write_bytes(bytes(bad_stream))

        bad_header = self.tmp_dir / "notgzip.csv.gz"
        bad_header.write_bytes(b"not a gzip stream at all" * 20)

        for bad_path in (truncated, half_truncated, corrupt, bad_header):
            with self.subTest(name=bad_path.name):
                proc = subprocess.run(
                    [
                        sys.executable,
                        str(CONVERT_SCRIPT),
                        "--input",
                        str(bad_path),
                        "--output",
                        str(self.tmp_dir / f"{bad_path.stem}.bin"),
                    ],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    check=False,
                )
                self.assertEqual(proc.returncode, 1, proc.stdout + proc.stderr)
                self.assertNotIn("Traceback", proc.stderr)


class DeterministicGzipToolTests(unittest.TestCase):
    def test_helper_determinism_and_header_flags(self):
        data = b"column1,column2\n" + b"1,value\n" * 5000
        a = build_expanded_sky.gzip_compress_deterministic(data)
        b = build_expanded_sky.gzip_compress_deterministic(data)
        self.assertEqual(a, b)
        self.assertEqual(gzip.decompress(a), data)
        self.assertEqual(a[4:8], b"\x00\x00\x00\x00")
        self.assertEqual(a[3] & 0x08, 0)

    def test_package_gzip_write_and_overwrite_guard(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            src = tmp / "src.csv"
            src.write_bytes(sample_rows().encode("utf-8"))
            dst = tmp / "out.csv.gz"
            n = build_expanded_sky.package_expanded_gzip(src, dst)
            self.assertEqual(n, dst.stat().st_size)
            self.assertEqual(gzip.decompress(dst.read_bytes()), src.read_bytes())

            with self.assertRaises(ConversionError) as ctx:
                build_expanded_sky.package_expanded_gzip(src, dst, overwrite=False)
            self.assertEqual(ctx.exception.code, "output_exists")

            n2 = build_expanded_sky.package_expanded_gzip(src, dst, overwrite=True)
            self.assertEqual(n2, n)


def synthetic_builder_csv(row_count=12) -> str:
    lines = [EXPANDED_HEADERS.rstrip("\n")]
    for i in range(row_count):
        hip = str(500 + i) if i < 3 else ""
        tyc = "" if i < 3 else f"TYC 10-{i}-1"
        src = "HYG v42" if i < 3 else "Tycho-2 (I/259/tyc2)"
        mag = (row_count - i) % 7 + 1.25  # deliberately unsorted magnitudes
        lines.append(f"{i},{hip},10,20,{15+i},{mag},G2V,0.5,1,0.2,0.3,,{src},{tyc},8.1,8.2")
    return "\n".join(lines) + "\n"


class ExpandedBuilderSyntheticTests(unittest.TestCase):
    def setUp(self):
        ctx = tempfile.TemporaryDirectory()
        self.addCleanup(ctx.cleanup)
        self.tmp_dir = Path(ctx.name)
        self.src = self.tmp_dir / "expanded.csv"
        self.src.write_text(synthetic_builder_csv(12), encoding="utf-8", newline="")

    def test_builder_slices_nested_prefixes_and_metadata(self):
        out_dir = self.tmp_dir / "out" / "nested"
        reports = build_expanded_sky.build_expanded_sky(self.src, out_dir)
        self.assertEqual(len(reports), 2)
        cats = [decode(reports[i].output_path.read_bytes()) for i in range(2)]
        for i, (cat, (size, filename, disp)) in enumerate(zip(cats, build_expanded_sky.SIZE_SPECS)):
            expected_rows = min(size, 12)
            self.assertEqual(cat.star_count, expected_rows)
            self.assertEqual(cat.header.display_name, disp)
            self.assertEqual(cat.header.flags, 3)
            self.assertEqual(cat.header.rotation, (0.0, 0.0, 0.0))
            self.assertEqual(cat.header.date, "2026-12-24T00:00:00Z")
            mags = [s.apparent_magnitude for s in cat.stars]
            self.assertEqual(mags, sorted(mags))
        # For 12-row pool both slices select the same 12 stars; headers differ by display name.
        self.assertEqual(reports[0].output_path.read_bytes()[256:], reports[1].output_path.read_bytes()[256:])
        self.assertEqual(cats[0].stars, cats[1].stars)

    def test_limit_pool_cap_and_overwrite_pair_guard(self):
        out_dir = self.tmp_dir / "limited"
        build_expanded_sky.build_expanded_sky(self.src, out_dir, limit=4)
        c250 = decode((out_dir / "hyg_v42_tycho2_250k.bin").read_bytes())
        c400 = decode((out_dir / "hyg_v42_tycho2_400k.bin").read_bytes())
        self.assertEqual(c250.star_count, 4)
        self.assertEqual(c400.star_count, 4)

        # Remove only 250k file, leave 400k existing: non-overwrite must create neither.
        p250 = out_dir / "hyg_v42_tycho2_250k.bin"
        p400 = out_dir / "hyg_v42_tycho2_400k.bin"
        p250.unlink()
        p400_before = p400.read_bytes()
        with self.assertRaises(ConversionError) as ctx:
            build_expanded_sky.build_expanded_sky(self.src, out_dir, overwrite=False)
        self.assertEqual(ctx.exception.code, "output_exists")
        self.assertFalse(p250.exists())
        self.assertEqual(p400.read_bytes(), p400_before)

        # No stray temp CSVs or .tmp files left in output dir.
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), [p400.name])

    def test_builder_calls_c12_and_produces_deterministic_bytes(self):
        d1 = self.tmp_dir / "d1"
        d2 = self.tmp_dir / "d2"
        build_expanded_sky.build_expanded_sky(self.src, d1)
        build_expanded_sky.build_expanded_sky(self.src, d2)
        for _, fname, _ in build_expanded_sky.SIZE_SPECS:
            self.assertEqual((d1 / fname).read_bytes(), (d2 / fname).read_bytes())

        real_report = ConversionReport(
            input_path=Path("x"),
            output_path=Path("y"),
            total_count=1,
            accepted_count=1,
            filtered_count=0,
            rejected_count=0,
            written_count=1,
            hero_count=0,
            limit=0,
            bytes_written=304,
            diagnostics=(),
        )
        with mock.patch.object(build_expanded_sky, "convert_hyg_catalog", return_value=real_report) as mocked:
            out = build_expanded_sky.build_expanded_sky(self.src, self.tmp_dir / "mocked")
        self.assertEqual(len(out), 2)
        self.assertEqual(mocked.call_count, 2)
        for call, (_, _, disp) in zip(mocked.call_args_list, build_expanded_sky.SIZE_SPECS):
            kwargs = call.kwargs
            self.assertEqual(kwargs["display_name"], disp)
            self.assertEqual(kwargs["limit"], 0)
            self.assertEqual(kwargs["strict"], False)
            self.assertEqual(kwargs["rotation"], (0.0, 0.0, 0.0))
            self.assertEqual(kwargs["date"], "2026-12-24T00:00:00Z")
        self.assertEqual(list((self.tmp_dir / "mocked").iterdir()), [])

    def test_builder_limit_invalid(self):
        with self.assertRaises(ConversionError) as ctx:
            build_expanded_sky.build_expanded_sky(self.src, self.tmp_dir / "bad", limit=-1)
        self.assertEqual(ctx.exception.code, "invalid_limit")


class CommittedExpandedAssetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.c250_raw = (ASSETS_CATALOGS / "hyg_v42_tycho2_250k.bin").read_bytes()
        cls.c400_raw = (ASSETS_CATALOGS / "hyg_v42_tycho2_400k.bin").read_bytes()
        cls.c250 = decode(cls.c250_raw)
        cls.c400 = decode(cls.c400_raw)

    def test_committed_bin_sizes_hashes_headers_and_counts(self):
        expected = (
            (self.c250_raw, self.c250, "hyg_v42_tycho2_250k.bin", 250000, 12_000_256, "HYG v42 + Tycho-2 Brightest 250k", 142_264),
            (self.c400_raw, self.c400, "hyg_v42_tycho2_400k.bin", 400000, 19_200_256, "HYG v42 + Tycho-2 Brightest 400k", 292_264),
        )
        for raw, cat, filename, count, file_size, name, zero_hip_count in expected:
            with self.subTest(name=filename):
                self.assertEqual(len(raw), file_size)
                self.assertEqual(hashlib.sha256(raw).hexdigest(), BIN_SHA256_PINS[filename])
                h = cat.header
                self.assertEqual(h.version, 6)
                self.assertEqual(h.flags, 3)
                self.assertTrue(h.read_only)
                self.assertTrue(h.has_custom_name)
                self.assertFalse(h.is_procedural)
                self.assertEqual(h.generation_seed, 42)
                self.assertEqual(h.gen_params, (0.0,) * 8)
                self.assertEqual(h.rotation, (0.0, 0.0, 0.0))
                self.assertEqual(h.date, "2026-12-24T00:00:00Z")
                self.assertEqual(h.display_name, name)
                self.assertEqual(cat.star_count, count)
                self.assertEqual(cat.hero_count, 492)
                self.assertEqual(len({s.source_id for s in cat.stars}), count)
                mags = [s.apparent_magnitude for s in cat.stars]
                self.assertEqual(mags, sorted(mags))
                zeros = sum(1 for s in cat.stars if s.source_id.is_synthesized_zero_hip)
                self.assertEqual(zeros, zero_hip_count)

    def test_nested_multiset_relation_between_250k_and_400k(self):
        def record_counter(raw, count):
            return collections.Counter(raw[256 + i * 48 : 256 + (i + 1) * 48] for i in range(count))

        c250 = record_counter(self.c250_raw, 250_000)
        c400 = record_counter(self.c400_raw, 400_000)
        self.assertLessEqual(c250, c400)  # exact nested record multiset relation

    def test_packaged_gzip_and_notice_files_integrity_and_tyc_columns(self):
        self.assertEqual(hashlib.sha256(COMMITTED_GZ.read_bytes()).hexdigest(), GZ_SHA256_PIN)
        raw_csv = gzip.decompress(COMMITTED_GZ.read_bytes())
        self.assertEqual(len(raw_csv), 109_728_330)

        with gzip.open(COMMITTED_GZ, mode="rt", encoding="utf-8", newline="") as handle:
            reader = csv.DictReader(handle)
            self.assertIn("tyc", reader.fieldnames)
            self.assertIn("BTmag", reader.fieldnames)
            self.assertIn("VTmag", reader.fieldnames)
            row_count = 0
            hyg_rows = 0
            tyc_rows = 0
            sample_tyc = None
            for row in reader:
                row_count += 1
                if row["source"] == "HYG v42":
                    hyg_rows += 1
                elif row["source"] == "Tycho-2 (I/259/tyc2)":
                    tyc_rows += 1
                    if row_count == 109401:
                        sample_tyc = row
            self.assertEqual(row_count, 400_000)
            self.assertEqual(hyg_rows, 109_400)
            self.assertEqual(tyc_rows, 290_600)
            self.assertIsNotNone(sample_tyc)
            self.assertTrue(sample_tyc["tyc"].startswith("TYC "))
            self.assertNotEqual(sample_tyc["BTmag"], "")
            self.assertNotEqual(sample_tyc["VTmag"], "")
            self.assertEqual(sample_tyc["hip"], "")

        self.assertEqual(hashlib.sha256(NOTICE_PATH.read_bytes()).hexdigest(), NOTICE_SHA256_PIN)
        self.assertEqual(hashlib.sha256(README_NOTICE_PATH.read_bytes()).hexdigest(), README_NOTICE_SHA256_PIN)

    def test_license_documents_carry_both_licenses_distinctly(self):
        data_license = (REPO_ROOT / "DATA_LICENSE.txt").read_text(encoding="utf-8")
        notices = (REPO_ROOT / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
        for text in (data_license, notices):
            self.assertIn("CC BY-SA 4.0", text)
            self.assertIn("CC BY-NC 3.0 IGO", text)
            self.assertIn("NonCommercial", text)
            self.assertIn("not cc by-sa", text.lower())
        self.assertIn("https://creativecommons.org/licenses/by-nc/3.0/igo/", data_license)


if __name__ == "__main__":
    unittest.main()
