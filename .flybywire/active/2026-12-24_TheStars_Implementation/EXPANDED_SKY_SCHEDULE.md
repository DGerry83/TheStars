# Expanded HYG + Tycho-2 Downstream Verification Schedule (C13E)

## Date: 2026-12-24

## Reason

`CHUNK_C13E_CONTRACT.md:15,38,60` requires scheduling both expanded real-sky binaries in C22 render verification and the 400k catalog in M11 measured benchmark coverage. C13E prompt critical constraints forbid editing `CHUNK_MAP.md`, `GATES.md`, and `PROGRESS_LOG.md` during C13E (and `CHUNK_C22` / M11 contracts are not yet created). Parent ruling C13E-D6 (ACCEPT) assigns this patch file to C13E and application of these patches to the parent after concurrent work completes.

## Exact `CHUNK_MAP.md` Row Replacements (Parent to Apply)

Apply with exact string replacement against `.flybywire/active/2026-12-24_TheStars_Implementation/CHUNK_MAP.md` (re-verify line contents first; line numbers shift as rows are inserted above).

### 1. C22 row (`CHUNK_MAP.md` chunk list — currently line 36)

Old:

```text
| C22 | Minimal external renderer consumer | Integration | `D3D11RendererTests.cpp`; `examples/MinimalD3D11/` | Known-star/overlap/state proof through external consumer; sample and tests pass | High | M6 | Pending |
```

New:

```text
| C22 | Minimal external renderer consumer | Integration | `D3D11RendererTests.cpp`; `examples/MinimalD3D11/` | Known-star/overlap/state proof through external consumer; sample and tests pass; loads and renders both expanded `hyg_v42_tycho2_250k.bin` and `hyg_v42_tycho2_400k.bin` alongside `RealSky.bin` | High | M6 | Pending |
```

### 2. C38 row (`CHUNK_MAP.md` chunk list — currently line 52)

Old:

```text
| C38 | Benchmark runner and reporting | Consumer | `IClock.h`, `SystemClock.h/.cpp`, `BenchmarkRunner.h/.cpp`; benchmark output/docs | Documented 1080p/4K and catalog-size reports with reference hardware; reproducible benchmark run passes | Med | M11 | Pending |
```

New:

```text
| C38 | Benchmark runner and reporting | Consumer | `IClock.h`, `SystemClock.h/.cpp`, `BenchmarkRunner.h/.cpp`; benchmark output/docs | Documented 1080p/4K and catalog-size reports with reference hardware, including `assets/catalogs/hyg_v42_tycho2_400k.bin` (400k stars); reproducible benchmark run passes | Med | M11 | Pending |
```

### 3. Milestone M6 gate row (`CHUNK_MAP.md` milestone table — currently line 151)

Old:

```text
| M6 | C19-C22 | External sample renders expected stars with additive overlap and restored caller state |
```

New:

```text
| M6 | C19-C22 | External sample renders expected stars with additive overlap and restored caller state, including loading and rendering both expanded 250k and 400k catalogs |
```

### 4. Milestone M11 gate row (`CHUNK_MAP.md` milestone table — currently line 156)

Old:

```text
| M11 | C37-C39 | Timings and reference reports exist; native safety and fault-injection checks pass |
```

New:

```text
| M11 | C37-C39 | Timings and reference reports exist (including measured 400k expanded catalog benchmarks at 1080p and 4K); native safety and fault-injection checks pass |
```

## Required Clauses for Future `CHUNK_C22_CONTRACT.md`

- Load and render `assets/catalogs/RealSky.bin`, `assets/catalogs/hyg_v42_tycho2_250k.bin`, and `assets/catalogs/hyg_v42_tycho2_400k.bin` through the library repository/reader pipeline and external renderer consumer.
- Verify expected star counts (`109,400`, `250,000`, `400,000`), hero counts (`492`), non-procedural flags, and successful validated load before rendering; capture render/readback evidence for each expanded catalog at least at 1080p and verify deterministic load + non-empty non-background pixels.
- Keep expanded catalogs marked noncommercial in any docs/notices associated with test runs (expanded data includes Tycho-2 CC BY-NC 3.0 IGO).

## Required Clauses for Future M11 Benchmark Contract (C38 / M11)

- Include `assets/catalogs/hyg_v42_tycho2_400k.bin` (`400,000` stars) explicitly in measured benchmark scenarios (in addition to `RealSky.bin` 109.4k and any procedural 50k/500k scenarios from the approved design).
- Measure at both 1080p and 4K with the approved render settings, CPU frame, total GPU, and per-pass GPU timings (where supported), and record reference hardware (CPU, GPU, driver, RAM, Windows version), catalog path, star count, render settings, and run count in benchmark output/docs.
- Treat missing `RealSky.bin` or `hyg_v42_tycho2_400k.bin` as a benchmark failure (not silently skipped scenario).

## Licensing Reminder for Downstream Contracts

Expanded assets include Tycho-2 CC BY-NC 3.0 IGO data with a NonCommercial restriction; downstream render/benchmark docs and reports must not describe expanded catalogs as CC BY-SA-only.
