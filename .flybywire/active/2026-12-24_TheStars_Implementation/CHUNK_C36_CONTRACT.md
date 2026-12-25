# Chunk Contract: Responsive Generator Authoring Integration

## Plan: TheStars Implementation
## Date: 2026-12-25
## Chunk ID: C36
## Advances Milestone: M10

### Scope

- Replace the presenter's synchronous generation path with C35 `GenerationJobQueue` and `StandardGenerationExecutor` while preserving all C34 catalog/render/export/session behavior.
- Pump worker completions on the renderer/UI owner thread, expose pending/running/cancel states, support superseding Generate requests, and keep the existing valid sky visible during work and after failure.
- Add deterministic presenter integration tests and real interactive/smoke responsiveness validation. This chunk completes M10 and the requested user-testable generator checkpoint.

### Inputs (must exist before starting)

- C35 is verified: joined worker, optional Core cancellation safe points, monotonic queue IDs, current-only completion buffering, owner-thread publication, and supersession cancellation.
- C34 is committed as `fe3cb47` with the complete interactive generator and deterministic preview/export/session smoke.
- C33 presenter/view-state and C34 passive view/action architecture are established.

### Outputs (must be created/changed)

- C36 updates to `GeneratorPresenter.h/.cpp`, `GeneratorViewState.h`, `GeneratorStateView.cpp`, presenter tests, and generator Composition/view only where required.
- Real worker construction/lifetime wiring in `src/Composition.cpp` and minimal smoke/test updates.
- README generator usage updates for asynchronous Generate/Cancel and supersession.
- `IMPEDIMENTS.md` Phase 0 disagreements and implementation/verification evidence.
- Retained final preview/report updates under ignored `build/generator-validation/` if behavior evidence changes.

### Required Behavior

- `Generate()` validates and submits the complete current recipe to `GenerationJobQueue`, stores the returned queue job ID as the presenter request ID, and returns after submission rather than running procedural generation on the UI thread.
- The presenter drains the queue explicitly from the renderer owner thread. Worker callbacks never mutate presenter, UI, catalog publisher, renderer, or D3D11 state. Queue listener delivery and all presenter completion mutations occur on the owner thread.
- Only the newest submitted request may become active. Starting a new Generate request supersedes/cancels prior work. A stale success, failure, cancellation, or late callback cannot replace the active catalog, base recipe, notifications, or error state.
- Track the submitted recipe separately from the editable draft. On accepted success, the submitted recipe becomes the active/base recipe. If the user edited settings during work, keep those edits and show Pending after completion; otherwise return to Idle. The active catalog remains valid throughout.
- Editing generation settings during running work is allowed and marks a pending draft. Generate remains available to supersede work. Read-only protection and field validation still apply.
- Add `CancelGeneration()` through the existing `generation.cancel` UI string/action. Explicit cancellation is quiet (no error modal), requests cooperative cancellation, preserves the active catalog, reports `status.generationCancelled`, and leaves any unapplied draft Pending.
- New, catalog load/replacement, delete, session restore, and shutdown must cancel/invalidate outstanding generation so late work cannot overwrite the newly selected state. Other catalog/render/export actions retain their C34 behavior.
- Generation failure/cancellation returns to Idle or Pending according to the unapplied draft, preserves the previous valid active catalog/path/dirty state, and records actionable errors only for actual failures.
- Measure and display generation elapsed time using a monotonic clock; document whether it is submission-to-owner-completion latency. Do not add GPU timing or C37 work.
- Composition constructs executor before queue and queue before presenter, with reverse/destructor lifetime safety. Remove listener references before presenter destruction. Explicit clean-exit shutdown cancels and joins before final session/settings persistence; every early return/destructor path also joins.
- The normal frame loop pumps generation outside the ImGui frame and then projects state/uploads only changed active snapshots. Existing camera, rotation-correct export, overwrite, and persistence behavior remains intact.

### Native / Hot-Path Checklist

- **Process-global state**: none; no environment mutation and automated sessions continue using isolated APPDATA.
- **Hot-path allocation**: one bounded queue pump per frame; no unbounded job history and no renderer steady-state allocation regression.
- **Resource symmetry**: executor worker is joined on clean close, cancellation, initialization/render failure, smoke completion, and destructor paths; no callback targets a destroyed presenter.

### Verification

- Build Debug/Release with zero errors and run full CTest.
- Presenter tests use a controllable executor/queue and cover asynchronous submission, owner-thread completion, overlapping Generate, newest success, stale success/failure/cancel drops, explicit Cancel, edits-during-run Pending behavior, failure preservation, load/new/delete/session invalidation, read-only/invalid guards, and shutdown lifetime.
- Verify real executor generation through presenter produces exactly the same canonical catalog as direct generation for fixed recipes, including a deterministic expanded-size or bounded stress recipe where practical.
- Real shell smoke must observe multiple rendered/responsive frames while a sufficiently large real generation is blocked/running, exercise cancel and supersession, and prove only the newest requested catalog becomes active. Use deterministic executor gates where needed; do not rely only on wall-clock sleeps.
- Run external-input interactive sessions in both configurations with isolated APPDATA, exercise generation/cancel/navigation/close, verify clean exit and no remaining processes or real-user settings changes.
- Re-run C34 rotated export/overwrite/session/preview checks and all C35 concurrency tests. Preserve all prior renderer/export artifacts.
- Run Release install/package and dependency audits; internal worker headers remain out of the public installed Core API except the approved optional generator cancellation parameter.
- Update retained preview/report with raw responsiveness, final-catalog, cancellation, and shutdown evidence. Clean temporary builds/caches after parent verification.
- Do not commit or push; the implementation lead reviews, records M10, commits, and pushes.

### Rollback

- Revert C36 presenter/view/Composition/test/doc wiring while preserving the verified C35 queue/executor and C34 generator. Restore synchronous presenter behavior only as part of the explicit rollback commit, not as a permanent dual-path runtime mode.
