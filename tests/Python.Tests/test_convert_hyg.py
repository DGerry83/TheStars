import contextlib
import io
import os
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

import convert_hyg
from thestars.catalog_format import decode
from thestars.reports import (
    MSG_CATALOG_WRITTEN,
    MSG_CONVERSION_SUMMARY,
    MSG_CSV_EMPTY,
    MSG_CSV_ROW,
    MSG_OUTPUT_EXISTS,
    MSG_VALIDATION_FAILED,
    MSG_VALIDATION_PASSED,
    ConversionReport,
    format_catalog_written,
    format_conversion_report,
    format_conversion_summary,
    format_csv_empty,
    format_csv_row_error,
    format_output_exists,
    format_validation_failed,
    format_validation_passed,
)

CLI_SCRIPT = REPO_ROOT / "tools" / "convert_hyg.py"
FIXTURE_CSV = REPO_ROOT / "tests" / "data" / "synthetic_stars.csv"
HEADER_LINE = "id,hip,x,y,z,mag,ci,dist,proper,spect\n"


def row_csv(hip, mag, proper="", x=1.0, y=0.0, z=0.0, ci=0.5, dist=10.0, row_id=1, spect="G2V"):
    return (
        f"{row_id},{hip},{x},{y},{z},{mag},{ci},{dist},{proper},{spect}\n"
    )


class ConvertTestCase(unittest.TestCase):
    def setUp(self):
        ctx = tempfile.TemporaryDirectory()
        self.addCleanup(ctx.cleanup)
        self.tmp_dir = Path(ctx.name)
        self._n = 0

    def make_dir(self):
        self._n += 1
        d = self.tmp_dir / f"d{self._n}"
        d.mkdir()
        return d

    def write_input(self, content: str, directory=None, name="input.csv") -> Path:
        directory = directory if directory is not None else self.make_dir()
        p = directory / name
        p.write_text(content, encoding="utf-8", newline="")
        return p

    def run_cli(self, args, cwd=None, with_pythonpath=False):
        env = dict(os.environ)
        if with_pythonpath:
            env["PYTHONPATH"] = str(TOOLS_DIR)
        else:
            env.pop("PYTHONPATH", None)
        return subprocess_run(args, cwd=cwd, env=env)


def subprocess_run(args, cwd, env):
    import subprocess

    return subprocess.run(
        [sys.executable, str(CLI_SCRIPT), *[str(a) for a in args]],
        cwd=str(cwd) if cwd is not None else str(REPO_ROOT),
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=False,
    )


class DefaultConversionTests(ConvertTestCase):
    def test_cli_default_success_stdout_and_c07_header(self):
        out_dir = self.make_dir()
        out = out_dir / "default.bin"
        proc = self.run_cli(["--input", FIXTURE_CSV, "--output", out])
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stderr, "")
        self.assertEqual(
            proc.stdout,
            f"Converted 4 stars; skipped 6 rows.\nWrote {out} (4 stars).\n",
        )
        self.assertEqual(len(proc.stdout.splitlines()), 2)
        self.assertEqual(proc.stdout.splitlines()[1].split(" (")[1], "4 stars).")

        raw = out.read_bytes()
        self.assertEqual(len(raw), 256 + 48 * 4)
        cat = decode(raw)
        self.assertEqual(cat.header.version, 6)
        self.assertEqual(cat.header.flags, 1)
        self.assertTrue(cat.header.read_only)
        self.assertFalse(cat.header.has_custom_name)
        self.assertFalse(cat.header.is_procedural)
        self.assertEqual(cat.header.generation_seed, 42)
        self.assertEqual(cat.header.gen_params, (0.0,) * 8)
        self.assertEqual(cat.header.rotation, (0.0, 0.0, 0.0))
        self.assertEqual(cat.header.display_name, "")
        self.assertEqual(cat.header.date, "")
        self.assertEqual(cat.star_count, 4)
        self.assertEqual(cat.hero_count, 2)
        self.assertEqual([s.apparent_magnitude for s in cat.stars], [0.5, 2.5, 3.0, 4.5])
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["default.bin"])

    def test_api_default_report_fields(self):
        out = self.make_dir() / "api.bin"
        report = convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out)
        self.assertIsInstance(report, ConversionReport)
        self.assertEqual(report.input_path, FIXTURE_CSV)
        self.assertEqual(report.output_path, out)
        self.assertEqual(report.total_count, 10)
        self.assertEqual(report.accepted_count, 4)
        self.assertEqual(report.filtered_count, 2)
        self.assertEqual(report.rejected_count, 4)
        self.assertEqual(report.written_count, 4)
        self.assertEqual(report.hero_count, 2)
        self.assertEqual(report.limit, 0)
        self.assertEqual(report.bytes_written, 448)
        self.assertEqual(len(report.diagnostics), 4)
        self.assertEqual(report.diagnostics, tuple(sorted(report.diagnostics, key=lambda d: d.line)))

    def test_relative_paths_from_caller_cwd_without_pythonpath(self):
        work = self.make_dir()
        src = self.write_input(
            HEADER_LINE
            + row_csv(10, 3.0, proper="A", row_id=1)
            + row_csv(11, 1.0, proper="B", row_id=2),
            directory=work,
            name="rel_in.csv",
        )
        self.assertTrue(src.is_file())
        proc = self.run_cli(["-i", "rel_in.csv", "-o", "rel_out.bin"], cwd=work, with_pythonpath=False)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stderr, "")
        self.assertEqual(
            proc.stdout,
            "Converted 2 stars; skipped 0 rows.\nWrote rel_out.bin (2 stars).\n",
        )
        self.assertTrue((work / "rel_out.bin").is_file())
        self.assertFalse((REPO_ROOT / "rel_out.bin").exists())

    def test_in_process_main_exit_codes(self):
        out = self.make_dir() / "inproc.bin"
        stdout = io.StringIO()
        stderr = io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            rc = convert_hyg.main(["-i", str(FIXTURE_CSV), "-o", str(out)])
        self.assertEqual(rc, 0)
        self.assertEqual(stderr.getvalue(), "")
        self.assertEqual(
            stdout.getvalue(),
            f"Converted 4 stars; skipped 6 rows.\nWrote {out} (4 stars).\n",
        )

        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            with self.assertRaises(SystemExit) as ctx:
                convert_hyg.main(["-i", "only_input.csv"])
        self.assertEqual(ctx.exception.code, 2)
        self.assertIn("usage:", err.getvalue())


class SortingAndLimitTests(ConvertTestCase):
    def test_stable_brightest_first_sorting_with_ties(self):
        src = self.write_input(
            HEADER_LINE
            + row_csv(101, "5.0", row_id=1)
            + row_csv(102, "2.0", row_id=2)
            + row_csv(103, "5.0", row_id=3)
            + row_csv(104, "-1.0", row_id=4)
            + row_csv(105, "2.0", row_id=5)
            + row_csv(106, "2.0", proper="", row_id=6),
        )
        out = self.make_dir() / "sorted.bin"
        report = convert_hyg.convert_hyg_catalog(src, out)
        self.assertEqual(report.written_count, 6)
        cat = decode(out.read_bytes())
        self.assertEqual([s.apparent_magnitude for s in cat.stars], [-1.0, 2.0, 2.0, 2.0, 5.0, 5.0])
        self.assertEqual([s.source_id.to_legacy_hipparcos() for s in cat.stars], [104, 102, 105, 106, 101, 103])

    def test_limit_after_sort_and_preserve_counts(self):
        out_dir = self.make_dir()
        out = out_dir / "limit2.bin"
        proc = self.run_cli(["-i", FIXTURE_CSV, "-o", out, "--limit", "2"])
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(
            proc.stdout,
            f"Converted 4 stars; skipped 6 rows.\nWrote {out} (2 stars).\n",
        )
        cat = decode(out.read_bytes())
        self.assertEqual(cat.star_count, 2)
        self.assertEqual(cat.hero_count, 2)
        self.assertEqual([s.apparent_magnitude for s in cat.stars], [0.5, 2.5])

        for limit_value, expected_written in ((1, 1), (3, 3), (100, 4)):
            out_case = out_dir / f"limit_{limit_value}.bin"
            rep = convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out_case, limit=limit_value)
            self.assertEqual(rep.accepted_count, 4)
            self.assertEqual(rep.written_count, expected_written)
            self.assertEqual(rep.limit, limit_value)
            self.assertEqual(decode(out_case.read_bytes()).star_count, expected_written)

    def test_negative_or_bad_limit_exit_codes(self):
        for bad in ("-1", "-50"):
            out = self.make_dir() / "never.bin"
            proc = self.run_cli(["-i", FIXTURE_CSV, "-o", out, "--limit", bad])
            self.assertEqual(proc.returncode, 2, proc.stderr)
            self.assertIn("usage:", proc.stderr)
            self.assertFalse(out.exists())

        for bad in ("abc", "1.5"):
            out = self.make_dir() / "never.bin"
            proc = self.run_cli(["-i", FIXTURE_CSV, "-o", out, "--limit", bad])
            self.assertEqual(proc.returncode, 2)
            self.assertFalse(out.exists())

        with self.assertRaises(convert_hyg.ConversionError) as ctx:
            convert_hyg.convert_hyg_catalog(FIXTURE_CSV, self.make_dir() / "x.bin", limit=-1)
        self.assertEqual(ctx.exception.code, "invalid_limit")

    def test_no_automatic_subset_or_extra_files(self):
        out_dir = self.make_dir()
        out = out_dir / "single.bin"
        convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out)
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["single.bin"])


class StrictAndMetadataTests(ConvertTestCase):
    def test_strict_failure_stderr_and_no_output_or_temps(self):
        out_dir = self.make_dir()
        out = out_dir / "strict_fail.bin"
        proc = self.run_cli(["-i", FIXTURE_CSV, "-o", out, "--strict"])
        self.assertEqual(proc.returncode, 1)
        self.assertEqual(proc.stdout, "")
        self.assertEqual(
            proc.stderr,
            "CSV row 8: dist: negative distance is invalid\n",
        )
        self.assertFalse(out.exists())
        self.assertEqual(list(out_dir.iterdir()), [])

        try:
            convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out, strict=True)
        except convert_hyg.ConversionError as err:
            self.assertEqual(err.code, "negative_distance")
            self.assertEqual(err.line, 8)
            self.assertEqual(err.field, "dist")
        else:
            self.fail("expected strict ConversionError")
        self.assertFalse(out.exists())

    def test_display_name_and_header_flags(self):
        out_dir = self.make_dir()
        for case_index, (name_arg, expected_name, expected_flags) in enumerate(
            (
                ("My Sky", "My Sky", 3),
                ("Ciel Synthétique", "Ciel Synthétique", 3),
                ("", "", 1),
                (None, "", 1),
            )
        ):
            with self.subTest(name=name_arg):
                out = out_dir / f"named_{case_index}.bin"
                cli_args = ["-i", FIXTURE_CSV, "-o", out]
                if name_arg is not None:
                    cli_args += ["--name", name_arg]
                proc = self.run_cli(cli_args)
                self.assertEqual(proc.returncode, 0, proc.stderr)
                cat = decode(out.read_bytes())
                self.assertEqual(cat.header.display_name, expected_name)
                self.assertEqual(cat.header.flags, expected_flags)
                self.assertEqual(cat.header.has_custom_name, bool(name_arg))
                self.assertFalse(cat.header.is_procedural)
                self.assertTrue(cat.header.read_only)

    def test_invalid_display_name_fails_before_temp_creation(self):
        out_dir = self.make_dir()
        out = out_dir / "too_long.bin"
        proc = self.run_cli(["-i", FIXTURE_CSV, "-o", out, "--name", "a" * 64])
        self.assertEqual(proc.returncode, 1)
        self.assertEqual(proc.stdout, "")
        self.assertTrue(proc.stderr)
        self.assertFalse(out.exists())
        self.assertEqual(list(out_dir.iterdir()), [])

    def test_api_rotation_and_date_metadata_for_c13_and_reproducible_bytes(self):
        d1 = self.make_dir()
        d2 = self.make_dir()
        common = dict(
            input_path=FIXTURE_CSV,
            display_name="Synthetic Real Sky Label",
            limit=0,
            rotation=(290.0, 0.0, 23.33),
            date="2026-12-24T00:00:00Z",
        )
        out1 = d1 / "r1.bin"
        out2 = d2 / "r2.bin"
        convert_hyg.convert_hyg_catalog(output_path=out1, **common)
        convert_hyg.convert_hyg_catalog(output_path=out2, **common)
        self.assertEqual(out1.read_bytes(), out2.read_bytes())
        cat = decode(out1.read_bytes())
        self.assertAlmostEqual(cat.header.rotation[0], 290.0, places=5)
        self.assertAlmostEqual(cat.header.rotation[1], 0.0, places=5)
        self.assertAlmostEqual(cat.header.rotation[2], 23.33, places=5)
        self.assertEqual(cat.header.date, "2026-12-24T00:00:00Z")
        self.assertEqual(cat.header.display_name, "Synthetic Real Sky Label")
        self.assertEqual(cat.header.flags, 3)
        self.assertEqual(cat.header.version, 6)

        proc1 = self.run_cli(["-i", FIXTURE_CSV, "-o", d1 / "cli1.bin"])
        proc2 = self.run_cli(["-i", FIXTURE_CSV, "-o", d2 / "cli2.bin"], cwd=self.tmp_dir)
        self.assertEqual(proc1.returncode, 0)
        self.assertEqual(proc2.returncode, 0)
        self.assertEqual((d1 / "cli1.bin").read_bytes(), (d2 / "cli2.bin").read_bytes())

    def test_invalid_rotation_or_date_metadata_rejected_cleanly(self):
        for kwargs in ({"rotation": (400.0, 0.0, 0.0)}, {"date": "d" * 32}, {"date": "bad\x00"}):
            with self.subTest(kwargs=kwargs):
                out_dir = self.make_dir()
                out = out_dir / "bad_meta.bin"
                with self.assertRaises(convert_hyg.ConversionError) as ctx:
                    convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out, **kwargs)
                self.assertEqual(ctx.exception.code, "invalid_metadata")
                self.assertFalse(out.exists())
                self.assertEqual(list(out_dir.iterdir()), [])


class FailureAndOverwriteTests(ConvertTestCase):
    def test_zero_valid_input_cli_and_api(self):
        src = self.write_input(
            HEADER_LINE
            + row_csv(0, "1", proper="Sol", x=0, y=0, z=0, row_id=1)
            + row_csv("9", "1", dist="500000", row_id=2),
        )
        out_dir = self.make_dir()
        out = out_dir / "zero.bin"
        proc = self.run_cli(["-i", src, "-o", out])
        self.assertEqual(proc.returncode, 1)
        self.assertEqual(proc.stdout, "")
        self.assertEqual(proc.stderr, f"No valid stars were found in {src}.\n")
        self.assertFalse(out.exists())
        self.assertEqual(list(out_dir.iterdir()), [])

        with self.assertRaises(convert_hyg.ConversionError) as ctx:
            convert_hyg.convert_hyg_catalog(src, out)
        self.assertEqual(ctx.exception.code, "csv_empty")

    def test_argparse_usage_errors_exit_2(self):
        cases = (
            [],
            ["-i", str(FIXTURE_CSV)],
            ["-o", "out.bin"],
            ["-i", str(FIXTURE_CSV), "-o", "out.bin", "--unknown"],
        )
        for args in cases:
            with self.subTest(args=args):
                proc = self.run_cli(args)
                self.assertEqual(proc.returncode, 2)
                self.assertEqual(proc.stdout, "")
                self.assertIn("usage:", proc.stderr)

    def test_missing_input_missing_columns_and_invalid_utf8_exit_1(self):
        missing_in = self.tmp_dir / "absent.csv"
        out_dir = self.make_dir()
        proc = self.run_cli(["-i", missing_in, "-o", out_dir / "a.bin"])
        self.assertEqual(proc.returncode, 1)
        self.assertEqual(proc.stderr.count("\n"), 1)
        self.assertFalse((out_dir / "a.bin").exists())

        bad_schema = self.write_input("id,hip,mag\n1,2,3\n", name="bad_schema.csv")
        proc2 = self.run_cli(["-i", bad_schema, "-o", out_dir / "b.bin"])
        self.assertEqual(proc2.returncode, 1)
        self.assertIn("x", proc2.stderr)

        bad_utf8 = self.make_dir() / "bad.bin.csv"
        bad_utf8.write_bytes(b"id,hip,x,y,z,mag,ci,dist,proper,spect\n1,1,1,0,0,3,0.5,2,\xff,G\n")
        proc3 = self.run_cli(["-i", bad_utf8, "-o", out_dir / "c.bin"])
        self.assertEqual(proc3.returncode, 1)
        self.assertTrue(proc3.stderr)
        self.assertEqual(list(out_dir.iterdir()), [])

    def test_overwrite_protection_preserves_existing_and_overwrite_replaces(self):
        out_dir = self.make_dir()
        out = out_dir / "exists.bin"
        sentinel = b"PRE_EXISTING_SENTINEL_BYTES"
        out.write_bytes(sentinel)

        proc = self.run_cli(["-i", FIXTURE_CSV, "-o", out])
        self.assertEqual(proc.returncode, 1)
        self.assertEqual(proc.stdout, "")
        self.assertEqual(
            proc.stderr,
            f"Output exists: {out}. Use --overwrite to replace it.\n",
        )
        self.assertEqual(out.read_bytes(), sentinel)
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["exists.bin"])

        with self.assertRaises(convert_hyg.ConversionError) as ctx:
            convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out, overwrite=False)
        self.assertEqual(ctx.exception.code, "output_exists")
        self.assertEqual(out.read_bytes(), sentinel)

        proc2 = self.run_cli(["-i", FIXTURE_CSV, "-o", out, "--overwrite"])
        self.assertEqual(proc2.returncode, 0, proc2.stderr)
        replaced = out.read_bytes()
        self.assertNotEqual(replaced, sentinel)
        self.assertEqual(len(decode(replaced).stars), 4)
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["exists.bin"])

    def test_overwrite_precedence_before_csv_read_and_zero_valid(self):
        out = self.make_dir() / "exists.bin"
        out.write_bytes(b"KEEP")
        missing_input = self.tmp_dir / "does_not_exist_xyz.csv"
        with self.assertRaises(convert_hyg.ConversionError) as ctx:
            convert_hyg.convert_hyg_catalog(missing_input, out, overwrite=False)
        self.assertEqual(ctx.exception.code, "output_exists")
        self.assertEqual(out.read_bytes(), b"KEEP")

    def test_missing_parent_not_created(self):
        out_dir = self.make_dir()
        missing_parent = out_dir / "not_created"
        out = missing_parent / "out.bin"
        with self.assertRaises(convert_hyg.ConversionError) as ctx:
            convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out)
        self.assertEqual(ctx.exception.code, "missing_parent")
        self.assertFalse(missing_parent.exists())

        proc = self.run_cli(["-i", FIXTURE_CSV, "-o", out])
        self.assertEqual(proc.returncode, 1)
        self.assertFalse(missing_parent.exists())
        self.assertEqual(list(out_dir.iterdir()), [])

    def test_existing_directory_target_failure_clean(self):
        out_dir = self.make_dir()
        target_dir = out_dir / "target.bin"
        target_dir.mkdir()
        proc = self.run_cli(["-i", FIXTURE_CSV, "-o", target_dir, "--overwrite"])
        self.assertEqual(proc.returncode, 1)
        self.assertTrue(target_dir.is_dir())
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["target.bin"])

    def test_injected_fsync_failure_preserves_old_file_and_cleans_temp(self):
        out_dir = self.make_dir()
        out = out_dir / "protected.bin"
        out.write_bytes(b"OLD_BYTES")
        with mock.patch.object(convert_hyg.os, "fsync", side_effect=OSError("injected fsync error")):
            with self.assertRaises(convert_hyg.ConversionError) as ctx:
                convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out, overwrite=True)
        self.assertEqual(ctx.exception.code, "write_failed")
        self.assertEqual(out.read_bytes(), b"OLD_BYTES")
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["protected.bin"])

        out_new = out_dir / "new_target.bin"
        with mock.patch.object(convert_hyg.os, "fsync", side_effect=OSError("injected fsync error")):
            with self.assertRaises(convert_hyg.ConversionError) as ctx2:
                convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out_new)
        self.assertEqual(ctx2.exception.code, "write_failed")
        self.assertFalse(out_new.exists())
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["protected.bin"])

    def test_injected_replace_failure_preserves_old_file_and_cleans_temp(self):
        out_dir = self.make_dir()
        out = out_dir / "protected.bin"
        out.write_bytes(b"OLD_BYTES_2")
        with mock.patch.object(convert_hyg.os, "replace", side_effect=PermissionError("injected replace denial")):
            with self.assertRaises(convert_hyg.ConversionError) as ctx:
                convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out, overwrite=True)
        self.assertEqual(ctx.exception.code, "write_failed")
        self.assertEqual(out.read_bytes(), b"OLD_BYTES_2")
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["protected.bin"])

    def test_overwrite_recheck_race_window_cleans_temp_and_preserves_newcomer(self):
        out_dir = self.make_dir()
        out = out_dir / "race.bin"
        real_mkstemp = convert_hyg.tempfile.mkstemp

        def create_and_plant(*args, **kwargs):
            fd, name = real_mkstemp(*args, **kwargs)
            out.write_bytes(b"RACE_WINNER")
            return fd, name

        with mock.patch.object(convert_hyg.tempfile, "mkstemp", side_effect=create_and_plant):
            with self.assertRaises(convert_hyg.ConversionError) as ctx:
                convert_hyg.convert_hyg_catalog(FIXTURE_CSV, out, overwrite=False)
        self.assertEqual(ctx.exception.code, "output_exists")
        self.assertEqual(out.read_bytes(), b"RACE_WINNER")
        self.assertEqual(sorted(p.name for p in out_dir.iterdir()), ["race.bin"])


class ReportsFormattingTests(ConvertTestCase):
    def test_exact_approved_strings(self):
        self.assertEqual(MSG_CONVERSION_SUMMARY, "Converted {accepted} stars; skipped {rejected} rows.")
        self.assertEqual(MSG_CATALOG_WRITTEN, "Wrote {path} ({count} stars).")
        self.assertEqual(MSG_CSV_ROW, "CSV row {line}: {error}")
        self.assertEqual(MSG_CSV_EMPTY, "No valid stars were found in {path}.")
        self.assertEqual(MSG_OUTPUT_EXISTS, "Output exists: {path}. Use --overwrite to replace it.")
        self.assertEqual(MSG_VALIDATION_PASSED, "Validation passed: {path} ({count} stars).")
        self.assertEqual(MSG_VALIDATION_FAILED, "Validation failed: {path}: {error}")

        self.assertEqual(format_conversion_summary(4, 6), "Converted 4 stars; skipped 6 rows.")
        self.assertEqual(format_catalog_written("out.bin", 4), "Wrote out.bin (4 stars).")
        self.assertEqual(format_csv_row_error(3, "bad", "mag"), "CSV row 3: mag: bad")
        self.assertEqual(format_csv_row_error(3, "bad"), "CSV row 3: bad")
        self.assertEqual(format_csv_empty("in.csv"), "No valid stars were found in in.csv.")
        self.assertEqual(format_output_exists("out.bin"), "Output exists: out.bin. Use --overwrite to replace it.")
        self.assertEqual(format_validation_passed("a.bin", 109400), "Validation passed: a.bin (109400 stars).")
        self.assertEqual(format_validation_failed("a.bin", "bad magic"), "Validation failed: a.bin: bad magic")

    def test_format_conversion_report_exact_two_lines(self):
        rep = ConversionReport(
            input_path=Path("in.csv"),
            output_path=Path("out.bin"),
            total_count=10,
            accepted_count=4,
            filtered_count=2,
            rejected_count=4,
            written_count=3,
            hero_count=1,
            limit=3,
            bytes_written=400,
            diagnostics=(),
        )
        self.assertEqual(
            format_conversion_report(rep),
            "Converted 4 stars; skipped 6 rows.\nWrote out.bin (3 stars).",
        )

    def test_cli_help_text_matches_design(self):
        parser = convert_hyg.build_parser()
        help_text = parser.format_help()
        for text in (
            convert_hyg.HELP_DESCRIPTION,
            convert_hyg.HELP_INPUT,
            convert_hyg.HELP_OUTPUT,
            convert_hyg.HELP_NAME,
            convert_hyg.HELP_LIMIT,
            convert_hyg.HELP_STRICT,
            convert_hyg.HELP_OVERWRITE,
        ):
            self.assertIn(text, help_text)


if __name__ == "__main__":
    unittest.main()
