import contextlib
import io
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DIR = REPO_ROOT / "tools"
for entry in (str(TOOLS_DIR), str(Path(__file__).resolve().parent)):
    if entry not in sys.path:
        sys.path.insert(0, entry)

import validate_catalog
from thestars.catalog_format import StrcFormatError

REAL_SKY = REPO_ROOT / "assets" / "catalogs" / "RealSky.bin"
GOLDEN_V4 = REPO_ROOT / "tests" / "data" / "minimal_v4.bin"
GOLDEN_V5 = REPO_ROOT / "tests" / "data" / "minimal_v5.bin"
GOLDEN_V6 = REPO_ROOT / "tests" / "data" / "minimal_v6.bin"
VALIDATOR_SCRIPT = TOOLS_DIR / "validate_catalog.py"


def run_validator_subprocess(args, cwd=REPO_ROOT):
    return subprocess.run(
        [sys.executable, str(VALIDATOR_SCRIPT), *[str(a) for a in args]],
        cwd=str(cwd),
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=False,
    )


class ValidatorCliTests(unittest.TestCase):
    def setUp(self):
        ctx = tempfile.TemporaryDirectory()
        self.addCleanup(ctx.cleanup)
        self.tmp_dir = Path(ctx.name)
        self.v6_bytes = GOLDEN_V6.read_bytes()

    def write_mutated(self, data: bytes, name="bad.bin") -> Path:
        p = self.tmp_dir / name
        p.write_bytes(data)
        return p

    def test_real_sky_success_exact_stdout(self):
        rel = "assets/catalogs/RealSky.bin"
        proc = run_validator_subprocess([rel], cwd=REPO_ROOT)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stdout, f"Validation passed: {rel} (109400 stars).\n")
        self.assertEqual(proc.stderr, "")

        cat = validate_catalog.validate_catalog_file(REAL_SKY)
        self.assertEqual(cat.star_count, 109400)
        self.assertEqual(cat.hero_count, 492)

    def test_legacy_v4_v5_v6_goldens_pass(self):
        for path in (GOLDEN_V4, GOLDEN_V5, GOLDEN_V6):
            with self.subTest(path=path.name):
                proc = run_validator_subprocess([path])
                self.assertEqual(proc.returncode, 0, proc.stderr)
                self.assertEqual(
                    proc.stdout,
                    f"Validation passed: {path} (3 stars).\n",
                )
                self.assertEqual(proc.stderr, "")

    def test_missing_file_failure_format_and_exit_1(self):
        missing = self.tmp_dir / "missing_catalog.bin"
        proc = run_validator_subprocess([missing])
        self.assertEqual(proc.returncode, 1)
        self.assertEqual(proc.stdout, "")
        self.assertTrue(proc.stderr.startswith(f"Validation failed: {missing}: "))
        self.assertTrue(proc.stderr.endswith("\n"))
        self.assertEqual(proc.stderr.count("\n"), 1)

    def test_malformed_binary_cases_all_fail_cleanly(self):
        cases = {}

        bad_magic = bytearray(self.v6_bytes)
        bad_magic[0] ^= 0xFF
        cases["bad_magic"] = bytes(bad_magic)

        bad_ver = bytearray(self.v6_bytes)
        struct.pack_into("<H", bad_ver, 4, 9)
        cases["bad_version"] = bytes(bad_ver)

        cases["short_header"] = self.v6_bytes[:200]
        cases["truncated_record"] = self.v6_bytes[:-1]
        cases["trailing_byte"] = self.v6_bytes + b"\x00"

        bad_dist = bytearray(self.v6_bytes)
        struct.pack_into("<f", bad_dist, 256 + 4, float("nan"))
        cases["nan_distance"] = bytes(bad_dist)

        bad_dir = bytearray(self.v6_bytes)
        struct.pack_into("<3f", bad_dir, 256 + 16, 0.0, 0.0, 0.0)
        cases["zero_direction"] = bytes(bad_dir)

        bad_hero = bytearray(self.v6_bytes)
        struct.pack_into("<i", bad_hero, 12, 99)
        cases["wrong_hero_count"] = bytes(bad_hero)

        for name, blob in cases.items():
            with self.subTest(case=name):
                p = self.write_mutated(blob, f"{name}.bin")
                proc = run_validator_subprocess([p])
                self.assertEqual(proc.returncode, 1)
                self.assertEqual(proc.stdout, "")
                self.assertTrue(proc.stderr.startswith(f"Validation failed: {p}: "), proc.stderr)
                with self.assertRaises(StrcFormatError):
                    validate_catalog.validate_catalog_file(p)

    def test_duplicate_nonzero_source_ids_rejected_beyond_c07_codec(self):
        buf = bytearray(self.v6_bytes)
        struct.pack_into("<i", buf, 352, 10001)  # record 2 hip == record 0 hip (10001)
        p = self.write_mutated(bytes(buf), "dup_ids.bin")

        proc = run_validator_subprocess([p])
        self.assertEqual(proc.returncode, 1)
        self.assertEqual(proc.stdout, "")
        self.assertIn(f"Validation failed: {p}:", proc.stderr)
        self.assertIn("duplicate source ID", proc.stderr)
        with self.assertRaises(StrcFormatError) as ctx:
            validate_catalog.validate_catalog_file(p)
        self.assertEqual(ctx.exception.code, "duplicate_source_id")

    def test_in_process_main_and_argparse_exit_codes(self):
        label = str(GOLDEN_V6)
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = validate_catalog.main([label])
        self.assertEqual(rc, 0)
        self.assertEqual(out.getvalue(), f"Validation passed: {label} (3 stars).\n")
        self.assertEqual(err.getvalue(), "")

        missing = str(self.tmp_dir / "none.bin")
        out2, err2 = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out2), contextlib.redirect_stderr(err2):
            rc2 = validate_catalog.main([missing])
        self.assertEqual(rc2, 1)
        self.assertEqual(out2.getvalue(), "")
        self.assertTrue(err2.getvalue().startswith(f"Validation failed: {missing}:"))

        for bad_args in ([], ["a.bin", "b.bin"], ["--compare", "a.bin", "b.bin"]):
            with self.subTest(args=bad_args):
                e = io.StringIO()
                with contextlib.redirect_stderr(e):
                    with self.assertRaises(SystemExit) as ctx:
                        validate_catalog.main(bad_args)
                self.assertEqual(ctx.exception.code, 2)

    def test_help_and_description_strings(self):
        parser = validate_catalog.build_parser()
        help_text = parser.format_help()
        self.assertIn("Validate a TheStars or legacy STRC catalog.", help_text)
        self.assertIn("Input catalog path.", help_text)


if __name__ == "__main__":
    unittest.main()
