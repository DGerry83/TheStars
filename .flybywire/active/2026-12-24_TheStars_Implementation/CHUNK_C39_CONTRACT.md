# Chunk Contract: Native Safety and Fault-Injection Audit

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C39
## Advances Milestone: M11

### Scope

- Audit and strengthen D3D11 renderer, resource factory, state scope, and GPU timer behavior under partial construction, early failure, deferred query lifetime, teardown, and caller-state preservation.
- Add focused fault-injection/leak/allocation tests and minimal fixes for confirmed defects. Include the C37 non-reproduced intermediate test-process exit in the investigation without speculative changes.
- Complete M11 only after C37/C38 evidence and this audit pass. Do not begin C40 documentation or C41 release packaging.

### Inputs (must exist before starting)

- C37 nonblocking GPU timer, public statistics controls, deterministic fake backend, and hardware/WARP evidence are complete.
- C38 benchmark runner/reports and real hardware matrix are complete.
- Existing C19-C28 renderer/resource/state/cubemap/export tests and simulated device-removal seam pass.

### Outputs (must be created/changed)

- Focused changes to renderer/resource/timer implementations only for confirmed defects.
- New or extended tests under `tests/Infrastructure.Tests/` and minimal test build registration if needed.
- `IMPEDIMENTS.md` raw audit matrix, defect/root-cause evidence, and verification results.
- Optional retained native-audit report under ignored `build/native-audit/`.

### Required Audit Coverage

- Resource factory and renderer construction fail at each injectable stage with complete rollback, stable COM reference counts, no leaked partially created resources, and no publication of a partially valid renderer.
- Catalog upload, target resize, render, cubemap/readback, and profiling fail at checked stages while preserving the last valid catalog/resources and restoring every touched caller state.
- Timer query creation, disjoint Begin/End, deferred readback, ring saturation/reuse, disable/reset, non-removal degradation, device removal, and destruction balance resources without draining, spinning, detached work, or stale publication.
- Device-removal simulation remains internal and controlled; never reset a real GPU. Caller-directed recreation restores valid rendering after simulated removal.
- Zero steady-state heap allocation is verified for Render/GetStatistics and applicable UI projection. Allocation hooks distinguish initialization/resize/upload/report generation from steady measurement.
- Repeated fresh renderer/timer construction, resize, render, cubemap export, and destruction show stable COM refs and no accumulating resources.
- Benchmark/native CLIs release devices, contexts, event queries, COM apartments, and registry handles on every path.
- All public interfaces remain source-compatible unless a defect requires a documented pre-1.0 correction; no KSP/Unity/game dependencies enter any target.

### C37 Anomaly Follow-Up

- Review the recorded single early Debug offscreen-loop nonzero exit with empty stderr, subsequent clean repeats, and ASan evidence.
- Run the closest retained deterministic/offscreen reproduction under Debug, Release, and available ASan/native debugging checks with enough repeats to distinguish a current defect from a historical non-reproduced anomaly.
- Record raw exit/crash evidence. If not reproduced, state that root cause remains unconfirmed and make no unrelated timing change. A non-reproduced historical anomaly alone does not justify masking failures or claiming a fix.

### Native / Hot-Path Checklist

- **Process-global state**: no new mutable globals; test hooks remain instance-scoped and internal.
- **Hot-path allocation**: zero steady renderer/timer allocation; any confirmed fix preserves bounded resource lifetimes.
- **Resource symmetry**: audited success/early-failure/destruction paths release exactly once and preserve caller-owned objects.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Run focused fault/leak/state/allocation tests repeatedly in both configurations and available AddressSanitizer/native debug configurations.
- Run D3D11 debug-layer validation where available; separate driver/environment diagnostics from code failures.
- Exercise real hardware and WARP smoke paths after any confirmed fix, including timing-on/off output equivalence and a C38 short benchmark.
- Run Release install/external consumer checks and dependency audits; preserve all retained reports/images/exports and real user state.
- Record each audited path as PASS/FAIL/INVALID with raw evidence. Any FAIL blocks M11 and requires a confirmed fix or explicit session KILL; no silent waiver.
- Clean temporary outputs/caches. Do not commit or push; the implementation lead reviews, commits, and pushes.

### Rollback

- Revert C39 implementation/test changes while preserving C37/C38 profiling and benchmark features. Any confirmed production fix receives an isolated revert path and regression test.
