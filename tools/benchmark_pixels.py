#!/usr/bin/env python3
"""Stdlib tools to pack, compare, and aggregate A/B benchmark pixel captures and repeat runs."""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import operator
from pathlib import Path
import statistics
import struct
import sys
import zlib

PIXEL_FORMAT = "RGBA8_UNORM"


def _png_chunk(tag: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def encode_png_rgba8(width: int, height: int, rgba: bytes) -> bytes:
    if width <= 0 or height <= 0 or len(rgba) != width * height * 4:
        raise ValueError("encode_png_rgba8 size mismatch")
    stride = width * 4
    scanlines = b"".join(b"\x00" + rgba[y * stride:(y + 1) * stride] for y in range(height))
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(scanlines, 9))
        + _png_chunk(b"IEND", b"")
    )


def _load_index(raw_dir: Path) -> list[dict]:
    idx_path = raw_dir / "capture_index.json"
    if not idx_path.is_file():
        raise RuntimeError(f"Missing capture index: {idx_path}")
    doc = json.loads(idx_path.read_text(encoding="utf-8"))
    if doc.get("schemaVersion") != 1 or doc.get("format") != PIXEL_FORMAT:
        raise RuntimeError(f"Unsupported capture index schema/format: {idx_path}")
    entries = doc.get("scenarios")
    if not isinstance(entries, list) or not entries:
        raise RuntimeError(f"Empty or invalid scenarios list in {idx_path}")
    seen = set()
    for e in entries:
        sid = e.get("id")
        w, h, raw_bytes = e.get("width"), e.get("height"), e.get("rawBytes")
        if not isinstance(sid, str) or not sid or sid in seen:
            raise RuntimeError(f"Duplicate or invalid scenario id in index: {sid}")
        seen.add(sid)
        if not isinstance(w, int) or not isinstance(h, int) or w <= 0 or h <= 0 or raw_bytes != w * h * 4:
            raise RuntimeError(f"Invalid dimensions/rawBytes for scenario {sid}: {e}")
    return entries


def cmd_pack(raw_dir: Path, out_dir: Path, overwrite: bool) -> int:
    entries = _load_index(raw_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    planned: list[tuple[Path, bytes]] = []
    targets: list[Path] = []
    for e in entries:
        targets.append(out_dir / f"{e['id']}.rgba.zlib")
        targets.append(out_dir / f"{e['id']}.png")
    targets.append(out_dir / "pixel_manifest.json")
    if not overwrite:
        existing = [str(p) for p in targets if p.exists()]
        if existing:
            raise RuntimeError(f"Pixel bundle output file already exists (pass --overwrite to replace): {existing[0]}")

    manifest_entries = []
    compressed_blobs: list[tuple[Path, bytes, bytes]] = []
    png_blobs: list[tuple[Path, bytes]] = []
    raw_files: list[Path] = []

    for e in entries:
        sid = e["id"]
        w, h = e["width"], e["height"]
        raw_path = raw_dir / e["fileName"]
        if not raw_path.is_file():
            raise RuntimeError(f"Missing raw capture file: {raw_path}")
        raw = raw_path.read_bytes()
        if len(raw) != e["rawBytes"]:
            raise RuntimeError(f"Raw byte size mismatch for {sid}: {len(raw)} != {e['rawBytes']}")
        comp = zlib.compress(raw, 9)
        if zlib.decompress(comp) != raw:
            raise RuntimeError(f"Internal zlib round-trip check failed for {sid}")
        png = encode_png_rgba8(w, h, raw)
        raw_sha = hashlib.sha256(raw).hexdigest()
        ch_means = [round(sum(raw[c::4]) / (w * h), 6) for c in range(4)]
        ch_min = [min(raw[c::4]) for c in range(4)]
        ch_max = [max(raw[c::4]) for c in range(4)]
        compressed_blobs.append((out_dir / f"{sid}.rgba.zlib", comp, raw))
        png_blobs.append((out_dir / f"{sid}.png", png))
        raw_files.append(raw_path)
        manifest_entries.append({
            "id": sid,
            "width": w,
            "height": h,
            "rawBytes": len(raw),
            "rawRgbaSha256": raw_sha,
            "rgbaZlibSha256": hashlib.sha256(comp).hexdigest(),
            "rgbaZlibBytes": len(comp),
            "pngFileName": f"{sid}.png",
            "rgbaZlibFileName": f"{sid}.rgba.zlib",
            "channelMinRgba": ch_min,
            "channelMaxRgba": ch_max,
            "channelMeanRgba": ch_means,
        })

    for path, data, expected_raw in compressed_blobs:
        path.write_bytes(data)
        if zlib.decompress(path.read_bytes()) != expected_raw:
            raise RuntimeError(f"On-disk zlib round-trip failed for {path}")
    for path, data in png_blobs:
        path.write_bytes(data)

    manifest = {
        "schemaVersion": 1,
        "format": PIXEL_FORMAT,
        "compression": "zlib level 9 lossless RGBA8 row-major top-left",
        "rawRgbaDirectoryDeletedScratch": str(raw_dir),
        "scenarioCount": len(manifest_entries),
        "scenarios": manifest_entries,
    }
    (out_dir / "pixel_manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")

    for raw_path in raw_files:
        raw_path.unlink()
    print(f"Packed {len(manifest_entries)} pixel scenarios to {out_dir} (raw .rgba scratch deleted)")
    return 0


def compare_rgba_metrics(a: bytes, b: bytes, width: int, height: int) -> dict:
    if len(a) != width * height * 4 or len(b) != len(a):
        raise ValueError("compare_rgba_metrics byte length mismatch")
    bit_identical = (a == b)
    n_rgb = width * height * 3
    sum_abs = 0
    sum_sq = 0
    max_abs = 0
    changed = 0
    for c in range(3):
        s1 = a[c::4]
        s2 = b[c::4]
        ds = list(map(operator.sub, s1, s2))
        sum_abs += sum(map(abs, ds))
        sum_sq += sum([d * d for d in ds])
        cmax = max(ds)
        cmin = min(ds)
        max_abs = max(max_abs, cmax, -cmin)
        changed += len(ds) - ds.count(0)
    ds_a = list(map(operator.sub, a[3::4], b[3::4]))
    alpha_max = max(max(ds_a), -min(ds_a)) if ds_a else 0
    alpha_changed = (len(ds_a) - ds_a.count(0)) if ds_a else 0

    mean_abs = sum_abs / n_rgb if n_rgb else 0.0
    rms = math.sqrt(sum_sq / n_rgb) if n_rgb else 0.0
    return {
        "bitIdentical": bit_identical,
        "width": width,
        "height": height,
        "pixelCount": width * height,
        "rgbSampleCount": n_rgb,
        "changedRgbSampleCount": changed,
        "changedRgbSampleFraction": (changed / n_rgb) if n_rgb else 0.0,
        "maxAbsDiffByte": max_abs,
        "meanAbsDiffByte": mean_abs,
        "rmsByte": rms,
        "maxAbsDiffNormalized": max_abs / 255.0,
        "meanAbsDiffNormalized": mean_abs / 255.0,
        "rmsNormalized": rms / 255.0,
        "alphaMaxAbsDiffByte": alpha_max,
        "alphaChangedSampleCount": alpha_changed,
        "baselineRawRgbaSha256": hashlib.sha256(a).hexdigest(),
        "candidateRawRgbaSha256": hashlib.sha256(b).hexdigest(),
    }


def _load_bundle_pixels(bundle_dir: Path) -> tuple[dict, dict[str, bytes]]:
    manifest_path = bundle_dir / "pixel_manifest.json"
    if not manifest_path.is_file():
        raise RuntimeError(f"Missing pixel manifest: {manifest_path}")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if manifest.get("format") != PIXEL_FORMAT:
        raise RuntimeError(f"Unsupported pixel manifest format: {manifest.get('format')}")
    by_id: dict[str, bytes] = {}
    for e in manifest["scenarios"]:
        data = zlib.decompress((bundle_dir / e["rgbaZlibFileName"]).read_bytes())
        if len(data) != e["rawBytes"] or hashlib.sha256(data).hexdigest() != e["rawRgbaSha256"]:
            raise RuntimeError(f"Pixel integrity check failed for scenario {e['id']} in {bundle_dir}")
        by_id[e["id"]] = data
    return manifest, by_id


def cmd_compare(baseline_dir: Path, candidate_dir: Path, output: Path | None) -> int:
    bm, b_pix = _load_bundle_pixels(baseline_dir)
    cm, c_pix = _load_bundle_pixels(candidate_dir)
    b_ids = [e["id"] for e in bm["scenarios"]]
    c_ids = [e["id"] for e in cm["scenarios"]]
    if set(b_ids) != set(c_ids) or len(b_ids) != len(c_ids):
        raise RuntimeError(f"Baseline/candidate scenario ID sets differ: {len(b_ids)} vs {len(c_ids)}")

    results = []
    bit_count = 0
    worst_max = 0
    worst_rms = 0.0
    worst_mean = 0.0
    for e in bm["scenarios"]:
        sid = e["id"]
        ce = next(x for x in cm["scenarios"] if x["id"] == sid)
        if (e["width"], e["height"]) != (ce["width"], ce["height"]):
            raise RuntimeError(f"Dimension mismatch for {sid}: {(e['width'], e['height'])} vs {(ce['width'], ce['height'])}")
        m = compare_rgba_metrics(b_pix[sid], c_pix[sid], e["width"], e["height"])
        m["id"] = sid
        results.append(m)
        bit_count += 1 if m["bitIdentical"] else 0
        worst_max = max(worst_max, m["maxAbsDiffByte"])
        worst_rms = max(worst_rms, m["rmsByte"])
        worst_mean = max(worst_mean, m["meanAbsDiffByte"])

    report = {
        "schemaVersion": 1,
        "kind": "thestars-benchmark-pixel-comparison",
        "baselineDir": str(baseline_dir),
        "candidateDir": str(candidate_dir),
        "scenariosCompared": len(results),
        "bitIdenticalCount": bit_count,
        "allBitIdentical": bit_count == len(results),
        "worstMaxAbsDiffByte": worst_max,
        "worstMeanAbsDiffByte": worst_mean,
        "worstRmsByte": worst_rms,
        "definitions": {
            "pixelFormat": "RGBA8_UNORM final output readback bytes",
            "maxAbsDiffByte": "max over all 3*width*height RGB channel absolute byte differences (0..255)",
            "meanAbsDiffByte": "sum of RGB absolute byte differences / (3*width*height)",
            "rmsByte": "sqrt(sum of squared RGB byte differences / (3*width*height))",
            "normalized": "byte metrics divided by 255.0",
            "bitIdentical": "exact byte equality of full RGBA buffers (including alpha)",
        },
        "scenarios": results,
    }
    text = json.dumps(report, indent=2) + "\n"
    if output is not None:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(text, encoding="utf-8", newline="\n")
    print(f"Pixel comparison complete: scenarios={len(results)} bitIdentical={bit_count}/{len(results)} worstMax={worst_max} worstRms={worst_rms:.6f} worstMean={worst_mean:.6f} allBitIdentical={report['allBitIdentical']}")
    return 0


def _extract_scenario_metrics(s: dict) -> dict[str, float]:
    out: dict[str, float] = {
        "frameIntervalMs.mean": float(s["frameIntervalMs"]["mean"]),
        "gpuTotalMs.mean": float(s["gpuTotalMs"]["mean"]),
        "cpuSubmitMs.mean": float(s["cpuSubmitMs"]["mean"]),
        "fpsFromMeanFrameIntervalMs": float(s["fpsFromMeanFrameIntervalMs"]),
    }
    for p in s["passGpu"]:
        if p["expectedActive"]:
            out[f"pass:{p['name']}.mean"] = float(p["stats"]["mean"])
    return out


def _noise_stats(vals: list[float]) -> dict:
    n = len(vals)
    mean = statistics.fmean(vals)
    vmin = min(vals)
    vmax = max(vals)
    sd = statistics.stdev(vals) if n >= 2 else 0.0
    return {
        "count": n,
        "runValues": vals,
        "mean": mean,
        "median": statistics.median(vals),
        "min": vmin,
        "max": vmax,
        "spreadAbs": vmax - vmin,
        "spreadRel": ((vmax - vmin) / mean) if mean != 0.0 else None,
        "sampleStddevDdof1": sd,
        "relativeSampleStddev": (sd / mean) if mean != 0.0 else None,
    }


def cmd_noise(reports: list[Path], output: Path | None) -> int:
    if len(reports) < 2:
        raise RuntimeError("noise requires at least 2 report paths")
    docs = [json.loads(p.read_text(encoding="utf-8")) for p in reports]
    for d in docs:
        if not d.get("complete"):
            raise RuntimeError(f"Cannot aggregate noise from incomplete report (complete={d.get('complete')})")
    id_lists = [[s["id"] for s in d["scenarios"]] for d in docs]
    for ids in id_lists[1:]:
        if ids != id_lists[0]:
            raise RuntimeError("Report scenario ID lists differ across repeat runs")

    scenario_entries = []
    for idx, first_s in enumerate(docs[0]["scenarios"]):
        per_run_metrics = [_extract_scenario_metrics(docs[r]["scenarios"][idx]) for r in range(len(docs))]
        keys = sorted(per_run_metrics[0].keys())
        for k in keys:
            for m in per_run_metrics:
                if k not in m:
                    raise RuntimeError(f"Metric {k} missing or pass mask mismatch in repeat runs for {first_s['id']}")
        metrics_out = {k: _noise_stats([m[k] for m in per_run_metrics]) for k in keys}
        scenario_entries.append({
            "id": first_s["id"],
            "width": first_s["width"],
            "height": first_s["height"],
            "bloomMode": first_s["bloomMode"],
            "starSizeMode": first_s["starSizeMode"],
            "catalogKey": first_s["catalogKey"],
            "metrics": metrics_out,
        })

    report = {
        "schemaVersion": 1,
        "kind": "thestars-benchmark-repeat-noise",
        "reportPaths": [str(p) for p in reports],
        "repeatCount": len(reports),
        "scenarioCount": len(scenario_entries),
        "modes": [d.get("mode") for d in docs],
        "referenceGrades": [d.get("referenceGrade") for d in docs],
        "drivers": [d.get("driverRequest") for d in docs],
        "definitions": {
            "sampleUnit": "per-scenario summary metric values from each independent benchmark report (mean across measured frames/samples within each run)",
            "mean": "arithmetic mean of run values",
            "sampleStddevDdof1": "statistics.stdev (sample standard deviation, ddof=1) of run values",
            "spreadRel": "(max - min) / mean of run values (null if mean == 0)",
            "relativeSampleStddev": "sampleStddevDdof1 / mean (null if mean == 0)",
            "note": "Values are measured distributions without accept/reject threshold interpretation; pass: metrics only for passes with expectedActive=true in all repeats",
        },
        "scenarios": scenario_entries,
    }
    text = json.dumps(report, indent=2) + "\n"
    if output is not None:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(text, encoding="utf-8", newline="\n")
    print(f"Noise summary written for {len(scenario_entries)} scenarios from {len(reports)} repeat runs")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Pack/compare benchmark RGBA pixels and aggregate repeat noise (stdlib only).")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_pack = sub.add_parser("pack")
    p_pack.add_argument("--raw-dir", required=True)
    p_pack.add_argument("--out-dir", required=True)
    p_pack.add_argument("--overwrite", action="store_true")

    p_cmp = sub.add_parser("compare")
    p_cmp.add_argument("--baseline", required=True)
    p_cmp.add_argument("--candidate", required=True)
    p_cmp.add_argument("--output", default=None)

    p_noise = sub.add_parser("noise")
    p_noise.add_argument("--reports", nargs="+", required=True)
    p_noise.add_argument("--output", default=None)

    args = parser.parse_args(argv)
    try:
        if args.cmd == "pack":
            return cmd_pack(Path(args.raw_dir), Path(args.out_dir), args.overwrite)
        if args.cmd == "compare":
            return cmd_compare(Path(args.baseline), Path(args.candidate), Path(args.output) if args.output else None)
        if args.cmd == "noise":
            return cmd_noise([Path(p) for p in args.reports], Path(args.output) if args.output else None)
    except (OSError, ValueError, RuntimeError, KeyError, json.JSONDecodeError) as exc:
        print(f"benchmark_pixels error: {exc}", file=sys.stderr)
        return 1
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
