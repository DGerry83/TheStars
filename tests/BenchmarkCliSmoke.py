import csv
import hashlib
import json
import math
import os
import re
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

exe = Path(sys.argv[1]).resolve()
REPORT_NAMES = sorted([
    "benchmark_report.json",
    "benchmark_summary.csv",
    "benchmark_report.md",
    "environment.json",
])


def run_cli(args, env, cwd, timeout=90):
    result = subprocess.run([str(exe), *args], cwd=str(cwd), env=env,
                            capture_output=True, text=True, timeout=timeout)
    return result


def sha_bytes(data):
    return hashlib.sha256(data).hexdigest()


def check_stats(stats_obj, samples, label):
    assert isinstance(stats_obj, dict), f"{label}: stats not object"
    assert stats_obj["count"] == len(samples), f"{label}: count mismatch {stats_obj} vs {len(samples)}"
    assert stats_obj["valid"] == (len(samples) > 0), f"{label}: valid mismatch"
    if not samples:
        for key in ("min", "mean", "median", "max"):
            assert stats_obj[key] is None, f"{label}: expected null {key} on empty samples, got {stats_obj}"
        return
    expected_min = min(samples)
    expected_max = max(samples)
    expected_mean = sum(samples) / len(samples)
    expected_median = statistics.median(samples)
    for key, exp in (("min", expected_min), ("mean", expected_mean),
                     ("median", expected_median), ("max", expected_max)):
        got = stats_obj[key]
        assert isinstance(got, (int, float)) and math.isfinite(got), f"{label}: non-finite {key} {got}"
        tol = 1e-6 * max(1.0, abs(exp))
        assert abs(got - exp) <= tol, f"{label}: {key} mismatch got={got} expected={exp}"


def check_report_dir(out_dir, expected_scenarios, expected_frames, expected_ref_grade, expected_driver, is_warp, expected_sync_ms):
    names = sorted(p.name for p in Path(out_dir).iterdir() if p.is_file())
    assert names == REPORT_NAMES, f"unexpected report files in dir: {names}"

    json_path = Path(out_dir) / "benchmark_report.json"
    doc = json.loads(json_path.read_text(encoding="utf-8"))
    assert doc["schemaVersion"] == 1, doc.get("schemaVersion")
    assert doc["kind"] == "thestars-benchmark-report", doc.get("kind")
    assert doc["complete"] is True, f"report complete={doc.get('complete')} errors={doc.get('errors')}"
    assert doc["referenceGrade"] is expected_ref_grade, f"referenceGrade={doc['referenceGrade']}"
    assert doc["mode"] == ("full" if expected_scenarios == 32 else "smoke")
    assert doc["expectedScenarioCount"] == expected_scenarios
    assert doc["completedScenarioCount"] == expected_scenarios
    assert len(doc["scenarios"]) == expected_scenarios
    assert doc["errors"] == [] and doc["failedScenarioIds"] == []

    env_obj = doc["environment"]
    assert env_obj["driverType"] == expected_driver and env_obj["isHardware"] is (not is_warp)
    assert env_obj["buildConfiguration"] in ("Debug", "Release")
    assert env_obj["isDebugBuild"] is (env_obj["buildConfiguration"] == "Debug")
    assert re.match(r"^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$", env_obj["generatedUtcIso"]), env_obj["generatedUtcIso"]
    assert "Windows" in env_obj["osDescription"], env_obj["osDescription"]
    assert len(env_obj["cpuName"]) > 0 and env_obj["cpuLogicalCores"] > 0
    assert len(env_obj["gpuName"]) > 0 and len(env_obj["gpuDriverVersion"]) > 0
    assert isinstance(env_obj["gpuVendorId"], int) and isinstance(env_obj["gpuDeviceId"], int)
    assert isinstance(env_obj["gpuDedicatedVideoMemoryBytes"], int)

    meas = doc["measurement"]
    assert meas["syncStrategy"] == "offscreen_flush_event_sync"
    assert meas["eventRingSize"] == 8 and meas["maxFramesInFlight"] == 2 and meas["vsync"] is False
    assert meas["maxEventWaitMs"] == expected_sync_ms and meas["renderTargetFormat"] == "DXGI_FORMAT_R8G8B8A8_UNORM"
    for key in ("dedupRule", "frameIntervalDefinition", "cpuSubmitDefinition", "fpsDefinition",
                "passSampleDefinition", "cpuGenerationDefinition", "medianDefinition"):
        assert isinstance(meas[key], str) and len(meas[key]) > 10, f"missing measurement doc {key}"

    scenario_keys = set()
    for s in doc["scenarios"]:
        assert s["complete"] is True and s["stopReason"] == "complete", s["id"]
        assert s["measuredIterations"] == expected_frames, f"{s['id']} measured={s['measuredIterations']}"
        assert s["targetGpuSamples"] == expected_frames
        assert s["measuredFrames"] == expected_frames
        key = (s["width"], s["height"], s["catalogKey"], s["bloomMode"], s["starSizeMode"])
        scenario_keys.add(key)
        assert (s["width"], s["height"]) in ((1920, 1080), (3840, 2160))

        gpu_n = s["gpuTotalMs"]["count"]
        assert gpu_n == expected_frames, f"{s['id']} gpuN={gpu_n} expected={expected_frames}"
        samples = s["samples"]
        check_stats(s["gpuTotalMs"], samples["gpuTotalMs"], s["id"] + ".gpuTotal")
        check_stats(s["frameIntervalMs"], samples["frameIntervalsMs"], s["id"] + ".frame")
        check_stats(s["cpuSubmitMs"], samples["cpuSubmitMs"], s["id"] + ".cpuSubmit")
        assert len(samples["fps"]) == expected_frames and s["fps"]["count"] == expected_frames
        assert s["fps"]["valid"] is True and s["fpsFromMeanFrameIntervalMs"] is not None
        assert abs(s["fpsFromMeanFrameIntervalMs"] - 1000.0 / s["frameIntervalMs"]["mean"]) <= 1e-6 * (1000.0 / s["frameIntervalMs"]["mean"])
        assert all(v > 0 for v in samples["frameIntervalsMs"])
        assert s["invalidFrameIntervalCount"] == 0

        assert len(s["passGpu"]) == 6 and len(samples["passGpuMs"]) == 6
        for p in range(6):
            pass_expected_active = (s["bloomMode"] == "SoftHdr") or p in (0, 5)
            pj = s["passGpu"][p]
            assert pj["index"] == p and pj["expectedActive"] is pass_expected_active, f"{s['id']} pass {p} expectedActive"
            arr = samples["passGpuMs"][p]
            assert pj["sampleCount"] == pj["stats"]["count"] == len(arr)
            check_stats(pj["stats"], arr, f"{s['id']}.pass{p}")
            if pass_expected_active:
                assert pj["valid"] is True and len(arr) == expected_frames
            else:
                assert pj["valid"] is False and len(arr) == 0

        assert s["counts"]["countsValid"] is True
        assert s["counts"]["catalogStarCount"] == s["catalogStarCount"]
        assert s["counts"]["targetWidth"] == s["width"] and s["counts"]["targetHeight"] == s["height"]
        if s["catalogKey"] == "bundled400k":
            assert s["catalogStarCount"] == 400000 and s["catalogFileSizeBytes"] == 19200256
            assert s["recipe"] is None and s["cpuGenerationTimeValid"] is False and s["cpuGenerationTimeMs"] is None
            assert s["catalogLoadTimeValid"] is True and s["catalogLoadTimeMs"] is not None
        else:
            assert s["catalogStarCount"] in (50000, 100000, 500000)
            assert s["cpuGenerationTimeValid"] is True and isinstance(s["cpuGenerationTimeMs"], (int, float))
            assert s["cpuGenerationTimeMs"] >= 0 and s["cpuGenerationTimeMs"] < 1e6
            assert s["recipe"] is not None
            settings_map = s["recipe"]["settings"]
            assert settings_map["generation.seed"] == 12345
            assert settings_map["generation.count"] == s["catalogStarCount"]
            assert settings_map["generation.heroCount"] == 128 and len(settings_map) == 22

        assert abs(s["camera"]["verticalFovDegrees"] - 60.0) < 1e-3
        assert abs(s["renderSettings"]["legacyPixelSigma"] - 0.5) < 1e-9
        assert abs(s["renderSettings"]["angularSigma"] - 1.0) < 1e-9
        assert s["renderSettings"]["bloomMode"] == s["bloomMode"]
        assert s["renderSettings"]["sizeMode"] == s["starSizeMode"]

    assert len(scenario_keys) == expected_scenarios, f"expected {expected_scenarios} unique combos, got {len(scenario_keys)}"
    if expected_scenarios == 32:
        catalogs_seen = {k[2] for k in scenario_keys}
        assert catalogs_seen == {"proc50k", "proc100k", "proc500k", "bundled400k"}

    # CSV validation: exact row count, field counts, numeric agreement with JSON.
    csv_text = (Path(out_dir) / "benchmark_summary.csv").read_text(encoding="utf-8")
    rows_list = list(csv.reader(csv_text.splitlines()))
    header = rows_list[0]
    data_rows = rows_list[1:]
    assert len(data_rows) == expected_scenarios
    for row in data_rows:
        assert len(row) == len(header), f"ragged CSV row {len(row)} vs header {len(header)}"
    csv_dicts = list(csv.DictReader(csv_text.splitlines()))
    json_by_id = {s["id"]: s for s in doc["scenarios"]}
    assert len(csv_dicts) == expected_scenarios
    for row in csv_dicts:
        assert None not in row and None not in row.values()
        js = json_by_id[row["scenario_id"]]
        assert int(row["measured_iterations"]) == expected_frames
        assert int(row["gpu_total_count"]) == js["gpuTotalMs"]["count"]
        assert abs(float(row["gpu_total_mean_ms"]) - js["gpuTotalMs"]["mean"]) < 1e-5
        assert abs(float(row["frame_interval_mean_ms"]) - js["frameIntervalMs"]["mean"]) < 1e-5
        if js["bloomMode"] == "Classic":
            assert row["pass1_mean_ms"] == "" and row["pass2_mean_ms"] == ""

    md_text = (Path(out_dir) / "benchmark_report.md").read_text(encoding="utf-8")
    assert "# TheStars Benchmark Report" in md_text
    assert "## Environment" in md_text and "## Measurement and Synchronization Semantics" in md_text
    assert ("Non-reference report" in md_text) == (not expected_ref_grade)
    for s in doc["scenarios"]:
        assert s["id"] in md_text

    env_doc = json.loads((Path(out_dir) / "environment.json").read_text(encoding="utf-8"))
    assert env_doc["kind"] == "thestars-benchmark-environment" and env_doc["schemaVersion"] == 1
    assert env_doc["environment"]["gpuDriverVersion"] == env_obj["gpuDriverVersion"]
    assert env_doc["measurement"] == meas and env_doc["config"]["scenarioIds"] == [s["id"] for s in doc["scenarios"]]
    return doc


def main():
    with tempfile.TemporaryDirectory(prefix="thestars_c38_cli_") as tmp:
        root = Path(tmp)
        appdata = root / "appdata"
        work = root / "cwd"
        appdata.mkdir()
        work.mkdir()
        env = dict(os.environ)
        for k in list(env):
            if k.startswith("THESTARS_"):
                env.pop(k, None)
        env["APPDATA"] = str(appdata)

        bad_out = root / "bad_out"
        invalid_cases = [
            [],
            ["--help"],
            ["--version", "extra"],
            ["--full"],
            ["--smoke", "--output-dir", ""],
            ["--full", "--smoke", "--output-dir", str(bad_out)],
            ["--smoke", "--smoke", "--output-dir", str(bad_out)],
            ["--smoke", "--output-dir", str(bad_out), "--output-dir", str(bad_out)],
            ["--bogus", "--output-dir", str(bad_out)],
            ["--full", "--driver", "warp", "--output-dir", str(bad_out)],
            ["--smoke", "--driver", "bogus", "--output-dir", str(bad_out)],
            ["--smoke", "--output-dir", str(bad_out), "--warmup", "-1"],
            ["--smoke", "--output-dir", str(bad_out), "--warmup", "abc"],
            ["--smoke", "--output-dir", str(bad_out), "--warmup", "10001"],
            ["--smoke", "--output-dir", str(bad_out), "--frames", "0"],
            ["--smoke", "--output-dir", str(bad_out), "--frames", "10001"],
            ["--smoke", "--output-dir", str(bad_out), "--budget-ms", "0"],
            ["--smoke", "--output-dir", str(bad_out), "--budget-ms", "99999999"],
            ["--smoke", "--output-dir", str(bad_out), "--frames"],
            ["--smoke", "--output-dir", str(bad_out), "--overwrite", "--overwrite"],
            ["--smoke", "--output-dir", str(bad_out), "--sync-timeout-ms", "10"],
            ["--smoke", "--output-dir", str(bad_out), "--sync-timeout-ms", "70000"],
            ["--smoke", "--output-dir", str(bad_out), "--sync-timeout-ms", "abc"],
        ]
        for args in invalid_cases:
            r = run_cli(args, env, work)
            assert r.returncode == 2 and "Usage:" in r.stderr and r.stdout == "", (
                f"expected rc=2 usage for {args}, got rc={r.returncode} stdout={r.stdout!r} stderr={r.stderr!r}")
        assert not bad_out.exists(), "usage failure created output directory"
        assert list(work.iterdir()) == [], "usage failure wrote files to CWD"
        assert list(appdata.iterdir()) == [], "usage failure touched APPDATA"

        v = run_cli(["--version"], env, work)
        assert v.returncode == 0 and v.stdout == "TheStarsBenchmark 0.1.0\n" and v.stderr == ""

        hw_dir = root / "hw_smoke"
        r = run_cli(["--smoke", "--driver", "hardware", "--output-dir", str(hw_dir), "--warmup", "2", "--frames", "8"], env, work)
        assert r.returncode == 0 and r.stderr == "" and r.stdout.startswith("TheStarsBenchmark complete: mode=smoke scenarios=16/16"), (
            f"hw smoke failed rc={r.returncode} stdout={r.stdout!r} stderr={r.stderr!r}")
        assert list(work.iterdir()) == [], f"benchmark wrote to CWD: {list(work.iterdir())}"
        assert list(appdata.iterdir()) == [], f"benchmark touched APPDATA: {list(appdata.iterdir())}"
        check_report_dir(hw_dir, 16, 8, False, "hardware", is_warp=False, expected_sync_ms=250)

        # Overwrite refusal without flag leaves all 4 files byte-identical.
        before_hashes = {p.name: sha_bytes(p.read_bytes()) for p in hw_dir.iterdir()}
        refuse = run_cli(["--smoke", "--driver", "hardware", "--output-dir", str(hw_dir), "--warmup", "2", "--frames", "8"], env, work)
        assert refuse.returncode == 1 and "--overwrite" in refuse.stderr, (
            f"overwrite refusal rc={refuse.returncode} stderr={refuse.stderr!r}")
        after_hashes = {p.name: sha_bytes(p.read_bytes()) for p in hw_dir.iterdir()}
        assert before_hashes == after_hashes, "refused overwrite modified existing reports"

        # Overwrite with --overwrite succeeds and reports stay valid.
        ow = run_cli(["--smoke", "--driver", "hardware", "--output-dir", str(hw_dir), "--warmup", "1", "--frames", "5", "--overwrite"], env, work)
        assert ow.returncode == 0 and ow.stderr == ""
        check_report_dir(hw_dir, 16, 5, False, "hardware", is_warp=False, expected_sync_ms=250)

        # WARP short smoke: explicitly labeled non-hardware and non-reference.
        warp_dir = root / "warp_smoke"
        wr = run_cli(["--smoke", "--driver", "warp", "--output-dir", str(warp_dir), "--warmup", "1", "--frames", "4"], env, work, timeout=150)
        assert wr.returncode == 0 and wr.stderr == "", f"warp smoke failed rc={wr.returncode} stderr={wr.stderr!r}"
        check_report_dir(warp_dir, 16, 4, False, "warp", is_warp=True, expected_sync_ms=5000)

        # Failure propagation: missing bundled catalog in explicit --catalog-dir.
        empty_catalogs = root / "empty_catalogs"
        empty_catalogs.mkdir()
        fail_dir = root / "fail_reports"
        fr = run_cli(["--smoke", "--driver", "hardware", "--catalog-dir", str(empty_catalogs), "--output-dir", str(fail_dir)], env, work)
        assert fr.returncode == 1 and fr.stderr != "" and fr.stdout == "", f"expected rc=1 catalog failure, got {fr.returncode} {fr.stdout!r}"
        fail_doc = json.loads((fail_dir / "benchmark_report.json").read_text(encoding="utf-8"))
        assert fail_doc["complete"] is False and fail_doc["referenceGrade"] is False and len(fail_doc["errors"]) >= 1

        # Failure propagation: output-dir points at a regular file.
        file_out = root / "not_a_dir.bin"
        file_out.write_bytes(b"keep me intact")
        file_before = sha_bytes(file_out.read_bytes())
        bad_out_r = run_cli(["--smoke", "--driver", "hardware", "--output-dir", str(file_out)], env, work)
        assert bad_out_r.returncode == 1 and sha_bytes(file_out.read_bytes()) == file_before, "file output path failure modified input"

        # Bundled catalog untouched check (default resolution did not write to input).
        assert list(appdata.iterdir()) == [], "APPDATA touched after all runs"
        print(f"BenchmarkCliSmoke passed: usageCases={len(invalid_cases)} smokeHwScenarios=16 overwriteRefused=1 warpLabeled=1 failurePaths=2 appdataClean=1")


if __name__ == "__main__":
    main()
