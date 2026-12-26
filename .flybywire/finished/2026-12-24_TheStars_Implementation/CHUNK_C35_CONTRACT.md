# Chunk Contract: Worker Generation Queue and Standard Executor

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C35
## Advances Milestone: M10

### Scope

- Add the Application worker-execution boundary and newest-request `GenerationJobQueue` with monotonically increasing 64-bit request IDs, cooperative cancellation, owner-thread result draining, and explicit shutdown.
- Add Infrastructure `StandardGenerationExecutor`, which runs `ProceduralCatalogGenerator` on a dedicated worker thread and supports deterministic injected work for concurrency tests.
- Add comprehensive queue/executor concurrency and determinism tests. Do not wire the presenter, view, or Composition in this chunk; C36 owns that integration.

### Inputs (must exist before starting)

- C34 is complete and verified; the generator UI and synchronous presenter provide the integration target for C36.
- C17 `ProceduralCatalogGenerator::Generate` deterministically validates and generates a complete immutable `Catalog` from a `GenerationRecipe`.
- C10 `CatalogPublisher` validates and publishes immutable snapshots.
- The approved design requires generation on a worker, newest-request-wins behavior, no stale publication, previous-valid-sky preservation, and all catalog publication/D3D11 calls on the renderer owner thread.

### Outputs (must be created/changed)

- `src/Application/Generation/IGenerationExecutor.h`
- `src/Application/Generation/GenerationJobQueue.h/.cpp`
- `src/Infrastructure/Generation/StandardGenerationExecutor.h/.cpp`
- `tests/Application.Tests/GenerationJobTests.cpp`
- Infrastructure executor tests in `tests/Infrastructure.Tests/` and only the minimal test/CMake updates needed for target dependencies.
- `IMPEDIMENTS.md` Phase 0 disagreements and implementation/verification evidence.

### Required Contract

- `GenerationJobId` is a nonzero monotonically increasing `std::uint64_t`; IDs are assigned by the queue for each accepted submission and never reused within a queue instance. Rejected submissions do not disturb accepted work or current valid state.
- `IGenerationExecutor` exposes the planned `Start(jobId, recipe, completion) -> Result<None>`, `Cancel(jobId)`, and idempotent `Shutdown()` boundary. Completion carries the job ID, recipe or request identity needed for validation, and `Result<Catalog>`; cancellation uses `ErrorCode::Cancelled` and never produces a partial catalog.
- The standard executor has exactly one joined worker lifetime. New work supersedes pending work, requests cooperative cancellation of running work, and retains only the newest pending recipe. Every accepted job completes at most once. It never calls `CatalogPublisher`, presenter, ImGui, or D3D11.
- Worker completion callbacks may run on the worker thread, but the queue callback only records completion under its synchronization boundary. Catalog validation/publication and completion delivery to the presenter occur only when the owner thread explicitly drains/pumps the queue.
- The queue drops stale, cancelled, duplicate, and unknown completions without changing the active publisher snapshot. Only the newest request's successful drained result can publish. A newest-request failure returns an actionable failure and preserves the previous publisher snapshot.
- Public queue operations needed by C36 include submit/newest-request, cancel-current, owner-thread drain/pump, state/request inspection, and shutdown. Keep the API framework-neutral and standard-library-only in Application.
- Provide an injectable generation-work function in `StandardGenerationExecutor` for controlled blocking, cancellation, failure, and determinism tests. Default construction uses the real `ProceduralCatalogGenerator` and produces exactly the same catalog records as direct generation.
- Cooperative cancellation is checked at defined safe points. If current public generator APIs cannot observe cancellation during loops without an API change, report that as a Phase 0 disagreement with a minimal proposed extension; do not claim prompt mid-generation cancellation when only pre/post checks exist.
- Explicit `Shutdown()` rejects future work, requests cancellation, drains executor completion delivery safely, and joins the worker on every normal/destructor path. No callback or queue access may occur after destruction. Shutdown during blocked test work must release the blocker before join; tests must not deadlock or rely on detached threads.
- Queue and executor are non-copyable/non-movable unless a safe implementation is explicit. No global mutable state, detached threads, renderer/platform dependencies in Application, or steady-state rendering changes.

### Native / Hot-Path Checklist

- **Process-global state**: none; worker and synchronization primitives are instance-owned.
- **Hot-path allocation**: worker/queue allocations occur at submission/completion, not in renderer `Render`; callbacks are bounded and no unbounded completion history is retained.
- **Resource symmetry**: worker join and mutex/condition-variable lifetime are deterministic; completion callback ownership is released on every path; no thread remains after shutdown/destruction.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Queue tests cover monotonic IDs, accepted/rejected submission, latest request wins, overlapping requests, stale/duplicate/unknown completions, cancellation, newest failure preserving prior valid publication, owner-thread publication, and shutdown during work.
- Executor tests prove work runs off the caller thread, pending supersession, cancellation, at-most-once completion, failure propagation, idempotent shutdown, destructor join, and real-generator deterministic parity.
- Use deterministic synchronization (latches/condition variables), bounded timeouts, and failure diagnostics; no timing-only sleeps as correctness assertions.
- Run focused concurrency tests repeatedly in both configurations and record counts/timing. Run ThreadSanitizer only if available on this MSVC toolchain; otherwise perform a documented locking/lifetime audit.
- Confirm no Application dependency on Infrastructure/Windows/D3D11/ImGui/JSON, no public library dependency changes, and no C34 preview/export/session regressions.
- Clean temporary outputs/caches; preserve all existing retained validation artifacts. Do not commit or push; the implementation lead reviews, commits, and pushes.

### Rollback

- Remove the C35 queue/executor/tests and restore CMake/test registration only. Preserve C34 synchronous presenter/generator behavior and all previous library/renderer functionality.
