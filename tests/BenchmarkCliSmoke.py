import csv
import hashlib
import json
import math
import os
import re
import statistics
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

PIXEL_TOOL = Path(__file__).resolve().parent.parent / "tools" / "benchmark_pixels.py"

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


def s_pass4_empty(scenario_obj):
    return (scenario_obj["passGpu"][4]["expectedActive"] is False
            and scenario_obj["passGpu"][4]["valid"] is False
            and scenario_obj["passGpu"][4]["sampleCount"] == 0
            and scenario_obj["samples"]["passGpuMs"][4] == [])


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
            if s["bloomMode"] == "SoftHdr":
                pass_expected_active = (p in (0, 5)) or (p in (1, 2, 3) and s["renderSettings"]["bloomIntensity"] != 0.0)
            else:
                pass_expected_active = p in (0, 5)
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
        if js["bloomMode"] == "SoftHdr":
            assert row["pass4_mean_ms"] == "" and s_pass4_empty(json_by_id[row["scenario_id"]])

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


def run_pixel_tool(args, cwd):
    return subprocess.run([sys.executable, "-B", str(PIXEL_TOOL), *[str(a) for a in args]],
                          cwd=str(cwd), capture_output=True, text=True, timeout=120)


def decode_png_filter0(path):
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"PNG signature bad: {path}"
    pos = 8
    idat = bytearray()
    width = height = bit_depth = color_type = None
    while pos < len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        tag = data[pos + 4:pos + 8]
        payload = data[pos + 8:pos + 8 + length]
        crc = struct.unpack(">I", data[pos + 8 + length:pos + 12 + length])[0]
        assert (zlib.crc32(tag + payload) & 0xFFFFFFFF) == crc, f"PNG CRC mismatch on {tag}"
        pos += 12 + length
        if tag == b"IHDR":
            width, height, bit_depth, color_type, comp, filt, inter = struct.unpack(">IIBBBBB", payload)
            assert (bit_depth, color_type, comp, filt, inter) == (8, 6, 0, 0, 0), (bit_depth, color_type)
        elif tag == b"IDAT":
            idat.extend(payload)
        elif tag == b"IEND":
            break
    assert width and height and pos == len(data)
    raw_scan = zlib.decompress(bytes(idat))
    stride = width * 4
    assert len(raw_scan) == (stride + 1) * height
    rgba = bytearray()
    for y in range(height):
        row = raw_scan[y * (stride + 1):(y + 1) * (stride + 1)]
        assert row[0] == 0, f"unexpected filter byte {row[0]}"
        rgba.extend(row[1:])
    return width, height, bytes(rgba)


def check_pixel_bundle(bundle_dir, expected_ids):
    names = sorted(p.name for p in Path(bundle_dir).iterdir() if p.is_file())
    expected_names = sorted(["pixel_manifest.json"] + [f"{sid}.{ext}" for sid in expected_ids for ext in ("png", "rgba.zlib")])
    assert names == expected_names, f"bundle files mismatch: {names} vs {expected_names}"
    doc = json.loads((Path(bundle_dir) / "pixel_manifest.json").read_text(encoding="utf-8"))
    assert doc["format"] == "RGBA8_UNORM" and doc["scenarioCount"] == len(expected_ids)
    by_id = {e["id"]: e for e in doc["scenarios"]}
    assert set(by_id) == set(expected_ids)
    raw_by_id = {}
    for sid in expected_ids:
        e = by_id[sid]
        comp = (Path(bundle_dir) / e["rgbaZlibFileName"]).read_bytes()
        assert hashlib.sha256(comp).hexdigest() == e["rgbaZlibSha256"]
        raw = zlib.decompress(comp)
        assert len(raw) == e["rawBytes"] == e["width"] * e["height"] * 4
        assert sha_bytes(raw) == e["rawRgbaSha256"]
        pw, ph, png_raw = decode_png_filter0(Path(bundle_dir) / e["pngFileName"])
        assert (pw, ph) == (e["width"], e["height"]) and png_raw == raw, f"PNG lossless pixel mismatch for {sid}"
        raw_by_id[sid] = raw
    return raw_by_id


def make_fake_report(s0_mean, gpu_mean, cpu_mean=0.02):
    passes = []
    for i in range(6):
        active = i in (0, 5)
        passes.append({"index": i, "name": f"Pass{i}", "expectedActive": active, "valid": active,
                       "stats": {"mean": (0.1 * i) if active else None, "count": 4 if active else 0}})
    return {
        "complete": True, "mode": "custom", "referenceGrade": False, "driverRequest": "hardware",
        "scenarios": [{
            "id": "s0", "width": 100, "height": 50, "bloomMode": "Classic", "starSizeMode": "Legacy", "catalogKey": "proc50k",
            "frameIntervalMs": {"mean": s0_mean}, "gpuTotalMs": {"mean": gpu_mean}, "cpuSubmitMs": {"mean": cpu_mean},
            "fpsFromMeanFrameIntervalMs": 1000.0 / s0_mean, "passGpu": passes,
        }],
    }


def check_custom_and_pixels(root, env, work):
    appdata = root / "appdata"
    bad_out = root / "custom_bad_out"
    bad_cap = root / "custom_bad_cap"
    custom_usage_cases = [
        ["--custom", "--full", "--output-dir", str(bad_out)],
        ["--custom", "--smoke", "--output-dir", str(bad_out)],
        ["--custom", "--custom", "--output-dir", str(bad_out)],
        ["--custom", "--output-dir", str(bad_out), "--resolutions", "64x64", "--resolutions", "128x128"],
        ["--smoke", "--resolutions", "2560x1440", "--output-dir", str(bad_out)],
        ["--full", "--catalogs", "proc50k", "--output-dir", str(bad_out)],
        ["--smoke", "--blooms", "classic", "--output-dir", str(bad_out)],
        ["--full", "--sizes", "legacy", "--output-dir", str(bad_out)],
        ["--smoke", "--capture-dir", str(bad_cap), "--output-dir", str(bad_out)],
        ["--custom", "--resolutions", "0x1440", "--output-dir", str(bad_out)],
        ["--custom", "--resolutions", "2560", "--output-dir", str(bad_out)],
        ["--custom", "--resolutions", "axb", "--output-dir", str(bad_out)],
        ["--custom", "--resolutions", "2560x1440,2560x1440", "--output-dir", str(bad_out)],
        ["--custom", "--resolutions", "8193x100", "--output-dir", str(bad_out)],
        ["--custom", "--resolutions", "64x64,64x65,64x66,64x67,64x68,64x69,64x70,64x71,64x72", "--output-dir", str(bad_out)],
        ["--custom", "--catalogs", "proc50k,unknown", "--output-dir", str(bad_out)],
        ["--custom", "--catalogs", "proc50k,proc50k", "--output-dir", str(bad_out)],
        ["--custom", "--catalogs", "proc50k,,proc500k", "--output-dir", str(bad_out)],
        ["--custom", "--blooms", "Classic", "--output-dir", str(bad_out)],
        ["--custom", "--blooms", "classic,classic", "--output-dir", str(bad_out)],
        ["--custom", "--sizes", "Angular", "--output-dir", str(bad_out)],
        ["--custom", "--sizes", "legacy,legacy", "--output-dir", str(bad_out)],
        ["--custom", "--capture-dir", "", "--output-dir", str(bad_out)],
        ["--full", "--bloom-intensity", "0", "--output-dir", str(bad_out)],
        ["--smoke", "--bloom-intensity", "0.5", "--output-dir", str(bad_out)],
        ["--custom", "--bloom-intensity", "-0.1", "--output-dir", str(bad_out)],
        ["--custom", "--bloom-intensity", "2.5", "--output-dir", str(bad_out)],
        ["--custom", "--bloom-intensity", "nan", "--output-dir", str(bad_out)],
        ["--custom", "--bloom-intensity", "abc", "--output-dir", str(bad_out)],
        ["--custom", "--bloom-intensity", "0", "--bloom-intensity", "0", "--output-dir", str(bad_out)],
        ["--custom", "--bloom-intensity"],
        ["--custom", "--driver", "bogus", "--output-dir", str(bad_out)],
        ["--custom", "--warmup", "-1", "--output-dir", str(bad_out)],
        ["--custom", "--frames", "0", "--output-dir", str(bad_out)],
        ["--custom", "--budget-ms", "0", "--output-dir", str(bad_out)],
        ["--custom", "--sync-timeout-ms", "10", "--output-dir", str(bad_out)],
        ["--custom", "--resolutions"],
        ["--custom"],
    ]
    for args in custom_usage_cases:
        r = run_cli(args, env, work)
        assert r.returncode == 2 and "Usage:" in r.stderr and r.stdout == "", (
            f"custom usage expected rc=2 for {args}, got {r.returncode} {r.stdout!r} {r.stderr!r}")
    assert not bad_out.exists() and not bad_cap.exists(), "custom usage failure created output dirs"
    assert list(work.iterdir()) == [] and list(appdata.iterdir()) == []

    # Synthetic pixel pack/compare/noise unit tests (no GPU dependence).
    syn_a = root / "syn_raw_a"
    syn_a.mkdir()
    entries_a = []
    raw_map = {}
    for sid, w, h in (("synthetic_4x3", 4, 3), ("synthetic_2x2", 2, 2)):
        px = bytearray()
        for p in range(w * h):
            px.extend([(p * 7 + 3) % 251, (p * 11 + 5) % 249, (p * 13 + 1) % 247, 255])
        b = bytes(px)
        raw_map[sid] = b
        (syn_a / f"{sid}.rgba").write_bytes(b)
        entries_a.append({"id": sid, "width": w, "height": h, "rawBytes": len(b), "fileName": f"{sid}.rgba"})
    (syn_a / "capture_index.json").write_text(json.dumps({
        "schemaVersion": 1, "format": "RGBA8_UNORM", "scenarios": entries_a}), encoding="utf-8")

    syn_b = root / "syn_raw_b"
    syn_b.mkdir()
    mod = bytearray(raw_map["synthetic_4x3"])
    mod[0] = min(255, mod[0] + 25)
    mod[4 + 1] = max(0, mod[4 + 1] - 17)
    mod[8] = max(0, mod[8] - 9)
    mod[15] = 250  # alpha byte change
    syn_raw_b_data = {}
    for e in entries_a:
        sid = e["id"]
        b = bytes(mod) if sid == "synthetic_4x3" else raw_map[sid]
        syn_raw_b_data[sid] = b
        (syn_b / e["fileName"]).write_bytes(b)
    (syn_b / "capture_index.json").write_bytes((syn_a / "capture_index.json").read_bytes())

    bnd_a = root / "syn_bundle_a"
    bnd_b = root / "syn_bundle_b"
    pr = run_pixel_tool(["pack", "--raw-dir", syn_a, "--out-dir", bnd_a], work)
    assert pr.returncode == 0 and pr.stderr == "", f"syn pack failed: {pr.returncode} {pr.stderr!r}"
    raw_check = check_pixel_bundle(bnd_a, [e["id"] for e in entries_a])
    for sid, raw in raw_map.items():
        assert raw_check[sid] == raw
        assert not (syn_a / f"{sid}.rgba").exists(), "pack did not delete raw .rgba scratch"
    refuse_pack = run_pixel_tool(["pack", "--raw-dir", syn_b, "--out-dir", bnd_a], work)
    assert refuse_pack.returncode == 1, f"pack overwrite refusal failed: {refuse_pack.returncode}"

    prb = run_pixel_tool(["pack", "--raw-dir", syn_b, "--out-dir", bnd_b], work)
    assert prb.returncode == 0, f"syn pack b failed: {prb.stderr}"
    check_pixel_bundle(bnd_b, [e["id"] for e in entries_a])

    cmp_self = root / "cmp_self.json"
    rc_self = run_pixel_tool(["compare", "--baseline", bnd_a, "--candidate", bnd_a, "--output", cmp_self], work)
    assert rc_self.returncode == 0, f"compare self failed: {rc_self.stderr}"
    self_doc = json.loads(cmp_self.read_text(encoding="utf-8"))
    assert self_doc["allBitIdentical"] is True and self_doc["bitIdenticalCount"] == 2 and self_doc["worstRmsByte"] == 0

    cmp_ab = root / "cmp_ab.json"
    rc_ab = run_pixel_tool(["compare", "--baseline", bnd_a, "--candidate", bnd_b, "--output", cmp_ab], work)
    assert rc_ab.returncode == 0, f"compare ab failed: {rc_ab.stderr}"
    ab_doc = json.loads(cmp_ab.read_text(encoding="utf-8"))
    assert ab_doc["allBitIdentical"] is False and ab_doc["bitIdenticalCount"] == 1
    s0_metrics = next(x for x in ab_doc["scenarios"] if x["id"] == "synthetic_4x3")
    s1_metrics = next(x for x in ab_doc["scenarios"] if x["id"] == "synthetic_2x2")
    assert s1_metrics["bitIdentical"] is True and s1_metrics["rmsByte"] == 0.0
    diffs = []
    alpha_max = 0
    for i in range(0, len(mod), 4):
        for c in range(3):
            diffs.append(abs(mod[i + c] - raw_map["synthetic_4x3"][i + c]))
        alpha_max = max(alpha_max, abs(mod[i + 3] - raw_map["synthetic_4x3"][i + 3]))
    exp_mean = sum(diffs) / len(diffs)
    exp_rms = math.sqrt(sum(d * d for d in diffs) / len(diffs))
    assert s0_metrics["maxAbsDiffByte"] == max(diffs)
    assert abs(s0_metrics["meanAbsDiffByte"] - exp_mean) < 1e-12
    assert abs(s0_metrics["rmsByte"] - exp_rms) < 1e-12
    assert s0_metrics["alphaMaxAbsDiffByte"] == alpha_max

    noise_paths = []
    for idx, vals in enumerate(((0.20, 0.30, 0.10), (0.40, 0.60, 0.20), (0.01, 0.02, 0.03))):
        p = root / f"fake_rep_{idx}.json"
        p.write_text(json.dumps(make_fake_report(*vals)), encoding="utf-8")
        noise_paths.append(p)
    noise_out = root / "noise_out.json"
    nr = run_pixel_tool(["noise", "--reports", *noise_paths, "--output", noise_out], work)
    assert nr.returncode == 0, f"noise failed: {nr.stderr}"
    ndoc = json.loads(noise_out.read_text(encoding="utf-8"))
    assert ndoc["repeatCount"] == 3 and ndoc["scenarioCount"] == 1
    metrics = ndoc["scenarios"][0]["metrics"]
    assert "pass:Pass0.mean" in metrics and "pass:Pass1.mean" not in metrics
    ft_vals = [0.20, 0.40, 0.01]
    ft = metrics["frameIntervalMs.mean"]
    assert abs(ft["mean"] - statistics.fmean(ft_vals)) < 1e-12
    assert abs(ft["sampleStddevDdof1"] - statistics.stdev(ft_vals)) < 1e-12
    assert abs(ft["spreadRel"] - (max(ft_vals) - min(ft_vals)) / statistics.fmean(ft_vals)) < 1e-12
    assert ft["count"] == 3 and ft["min"] == 0.01 and ft["max"] == 0.4

    # Live hardware custom 1440p + capture + pack verification.
    hw_c_dir = root / "hw_custom_1440"
    hw_c_raw = root / "hw_custom_1440_raw"
    hw_c_bnd = root / "hw_custom_1440_bundle"
    r1440 = run_cli(["--custom", "--driver", "hardware", "--resolutions", "2560x1440", "--catalogs", "proc50k",
                     "--blooms", "softhdr", "--sizes", "legacy", "--warmup", "2", "--frames", "6",
                     "--output-dir", str(hw_c_dir), "--capture-dir", str(hw_c_raw)], env, work, timeout=120)
    assert r1440.returncode == 0 and r1440.stderr == "", f"hw custom 1440 failed: {r1440.returncode} {r1440.stderr!r}"
    assert r1440.stdout.startswith("TheStarsBenchmark complete: mode=custom scenarios=1/1 referenceGrade=0 outputDir=")
    doc1440 = json.loads((hw_c_dir / "benchmark_report.json").read_text(encoding="utf-8"))
    assert doc1440["complete"] is True and doc1440["referenceGrade"] is False and doc1440["mode"] == "custom"
    assert doc1440["expectedScenarioCount"] == 1 and doc1440["completedScenarioCount"] == 1
    s = doc1440["scenarios"][0]
    assert s["id"] == "2560x1440_proc50k_softhdr_legacy" and (s["width"], s["height"]) == (2560, 1440)
    assert s["catalogStarCount"] == 50000 and s["bloomMode"] == "SoftHdr" and s["starSizeMode"] == "Legacy"
    assert sorted(p.name for p in hw_c_dir.iterdir()) == REPORT_NAMES
    raw1440 = (hw_c_raw / "2560x1440_proc50k_softhdr_legacy.rgba").read_bytes()
    assert len(raw1440) == 2560 * 1440 * 4
    raw1440_sha = sha_bytes(raw1440)
    pk1440 = run_pixel_tool(["pack", "--raw-dir", hw_c_raw, "--out-dir", hw_c_bnd], work)
    assert pk1440.returncode == 0, f"hw 1440 pack failed: {pk1440.stderr}"
    hw_bnd_raw = check_pixel_bundle(hw_c_bnd, ["2560x1440_proc50k_softhdr_legacy"])
    assert sha_bytes(hw_bnd_raw["2560x1440_proc50k_softhdr_legacy"]) == raw1440_sha

    # Capture overwrite refusal: new output-dir (so reports write) but same existing capture-dir.
    refuse_cap2 = run_cli(["--custom", "--driver", "hardware", "--resolutions", "128x72", "--catalogs", "proc50k",
                           "--blooms", "classic", "--sizes", "legacy", "--warmup", "1", "--frames", "3",
                           "--output-dir", str(root / "refuse_cap_rep2"), "--capture-dir", str(root / "refuse_cap_dir")], env, work, timeout=120)
    assert refuse_cap2.returncode == 0
    cap_rep3 = run_cli(["--custom", "--driver", "hardware", "--resolutions", "128x72", "--catalogs", "proc50k",
                        "--blooms", "classic", "--sizes", "legacy", "--warmup", "1", "--frames", "3",
                        "--output-dir", str(root / "refuse_cap_rep3"), "--capture-dir", str(root / "refuse_cap_dir")], env, work, timeout=120)
    assert cap_rep3.returncode == 1 and "Capture output file already exists" in cap_rep3.stderr, (
        f"expected capture-specific refusal, got {cap_rep3.returncode} {cap_rep3.stderr!r}")
    rep3_report_doc = json.loads((root / "refuse_cap_rep3" / "benchmark_report.json").read_text(encoding="utf-8"))
    assert rep3_report_doc["complete"] is True and rep3_report_doc["mode"] == "custom"

    # Multi-resolution custom order check (1080p, 1440p, 4K).
    mr_out = root / "hw_custom_multires"
    mr = run_cli(["--custom", "--resolutions", "1920x1080,2560x1440,3840x2160", "--catalogs", "proc50k",
                  "--blooms", "classic", "--sizes", "angular", "--warmup", "1", "--frames", "4",
                  "--output-dir", str(mr_out)], env, work, timeout=120)
    assert mr.returncode == 0 and mr.stderr == "", f"multires custom failed: {mr.stderr}"
    mr_doc = json.loads((mr_out / "benchmark_report.json").read_text(encoding="utf-8"))
    assert mr_doc["mode"] == "custom" and mr_doc["referenceGrade"] is False and mr_doc["complete"] is True
    assert [(s["width"], s["height"]) for s in mr_doc["scenarios"]] == [(1920, 1080), (2560, 1440), (3840, 2160)]
    assert all(s["id"].endswith("_proc50k_classic_angular") for s in mr_doc["scenarios"])

    # Zero-intensity Soft custom control: bloom passes skipped/inactive with zero samples, StarSplat+Composite active.
    z_dir = root / "hw_custom_bi0"
    zr = run_cli(["--custom", "--driver", "hardware", "--resolutions", "320x180", "--catalogs", "proc50k",
                  "--blooms", "softhdr", "--sizes", "legacy", "--bloom-intensity", "0", "--warmup", "1", "--frames", "4",
                  "--output-dir", str(z_dir)], env, work, timeout=120)
    assert zr.returncode == 0 and zr.stderr == "", f"bi0 custom failed: {zr.returncode} {zr.stderr!r}"
    zdoc = json.loads((z_dir / "benchmark_report.json").read_text(encoding="utf-8"))
    assert zdoc["complete"] is True and zdoc["referenceGrade"] is False and zdoc["expectedScenarioCount"] == 1
    zs = zdoc["scenarios"][0]
    assert zs["id"] == "320x180_proc50k_softhdr_legacy_bi0" and zs["renderSettings"]["bloomIntensity"] == 0.0
    for p in range(6):
        act = p in (0, 5)
        assert zs["passGpu"][p]["expectedActive"] is act and zs["passGpu"][p]["valid"] is act
        assert zs["passGpu"][p]["sampleCount"] == (4 if act else 0)
    nzr = run_cli(["--custom", "--driver", "hardware", "--resolutions", "320x180", "--catalogs", "proc50k",
                   "--blooms", "softhdr", "--sizes", "legacy", "--bloom-intensity", "0.5", "--warmup", "1", "--frames", "4",
                   "--output-dir", str(root / "hw_custom_bi05")], env, work, timeout=120)
    assert nzr.returncode == 0 and nzr.stderr == ""
    nzs = json.loads((root / "hw_custom_bi05" / "benchmark_report.json").read_text(encoding="utf-8"))["scenarios"][0]
    assert nzs["renderSettings"]["bloomIntensity"] == 0.5
    assert all(nzs["passGpu"][p]["expectedActive"] is (p != 4) for p in range(6))

    # Small WARP custom run with bundled400k and pixel capture.
    warp_c_dir = root / "warp_custom"
    warp_c_raw = root / "warp_custom_raw"
    warp_c_bnd = root / "warp_custom_bundle"
    wc = run_cli(["--custom", "--driver", "warp", "--resolutions", "320x180", "--catalogs", "bundled400k",
                  "--blooms", "softhdr", "--sizes", "angular", "--warmup", "1", "--frames", "2",
                  "--output-dir", str(warp_c_dir), "--capture-dir", str(warp_c_raw)], env, work, timeout=150)
    assert wc.returncode == 0 and wc.stderr == "", f"warp custom failed: {wc.returncode} {wc.stderr!r}"
    wc_doc = json.loads((warp_c_dir / "benchmark_report.json").read_text(encoding="utf-8"))
    assert wc_doc["mode"] == "custom" and wc_doc["driverRequest"] == "warp" and wc_doc["referenceGrade"] is False
    assert wc_doc["environment"]["isHardware"] is False and wc_doc["complete"] is True
    assert wc_doc["scenarios"][0]["id"] == "320x180_bundled400k_softhdr_angular"
    wpw = run_pixel_tool(["pack", "--raw-dir", warp_c_raw, "--out-dir", warp_c_bnd], work)
    assert wpw.returncode == 0, f"warp pack failed: {wpw.stderr}"
    check_pixel_bundle(warp_c_bnd, ["320x180_bundled400k_softhdr_angular"])

    assert list(appdata.iterdir()) == [], "custom runs touched APPDATA"
    assert list(work.iterdir()) == [], f"custom runs wrote files to CWD: {list(work.iterdir())}"
    print(f"BenchmarkCliSmoke E0 checks passed: customUsageCases={len(custom_usage_cases)} hwCustom1440CapturePack=1 "
          "captureOverwriteRefused=1 customMultiRes=3 warpCustomPixelBundle=1 syntheticPixelCompareAndNoise=1")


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
        check_custom_and_pixels(root, env, work)


if __name__ == "__main__":
    main()
