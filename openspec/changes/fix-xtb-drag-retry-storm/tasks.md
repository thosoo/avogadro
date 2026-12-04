## 1. Failure accounting funnel

- [x] 1.1 Add the failed-evaluation counter to `XtbEngine` (member + const accessor + tool-visible signal or member), incremented in `evaluateOnce()` on every failed singlepoint including retry-recovered ones; verify it compiles and the accessor returns 0 on a clean headless water session (`./bin/xtbenginetest -functions` baseline run)
- [x] 1.2 Route the deferred-latch counter through the funnel: increment per failed evaluation, tick-granular reset (a pass with zero failed evaluations resets; a pointer-authored move resets the streak); verify the existing D9 seam tests still pass and update their tick arithmetic for tick-granular reset (`QT_QPA_PLATFORM=offscreen ./bin/xtbenginetest`)
- [x] 1.3 Count baseline failures during an active drag: remove the bare `continue` path's invisibility so a failing baseline feeds the latch (non-drag baseline keeps immediate latch); verify with a seam-driven or scripted strained-geometry headless session that the latch engages after the threshold instead of skipping forever

## 2. Bounded retry cost

- [x] 2.1 Add the per-tick elevated-retry flag: the run loop clears it at the top of each pass; `evaluateOnce()` retries (destroy/recreate + cold full-accuracy SCF) only on the first failed evaluation of a tick; verify via a failing-geometry headless drag that at most one recreate cycle happens per tick (assert via existing qWarning count or a debug counter)
- [x] 2.2 Stop the line search at the first failed trial in `LBfgs::step` (return step-failed without accepting); accept the small-step fallback only when its evaluation succeeds, otherwise leave the accepted point untouched; verify with a unit seam (failing evaluator callback) that a step performs exactly 2 evaluations after the first failure and never accepts NaN
- [x] 2.3 Keep the D9 drag-catch-up loop consistent with step-failed returns (a failed step breaks the multi-step loop like `m_evalFailed` does today); verify the fast-flick catch-up test still passes

## 3. Accuracy semantics

- [x] 3.1 Replace `kXtbInteractiveAccuracy = 0.1` with the steady-state value 1.0 and update the comment to record the inverted-semantics evidence (scfconv/intcut formulas, measured iteration deltas); verify the constant change compiles and `setInteractive` still toggles only the budget
- [x] 3.2 Measure the awkward-class iteration counts at acc 1.0 (30-atom ipso-carbon 12 Å pull headless, xtbenginetest mid-size regression) and confirm the atom-scaled budget contains them; record numbers in the task notes and decide budget-vs-looser-accuracy per design.md's open question
- [x] 3.3 Re-run the physics suite for drag-quality regressions (water reference geometry, ethane H-H floor bars) and confirm all green: `QT_QPA_PLATFORM=offscreen ./bin/xtbphysicstest && ./bin/xtbenginetest`

## 4. Visibility and tests

- [x] 4.1 Surface the nonzero failure count in the HUD status line (scoped to the active drag, cleared on reset), through the existing paint path that carries bond-strain text; verify in the headless repro by asserting the published status/count transitions, and visually in a manual GUI smoke run if available
- [x] 4.2 Strengthen `midSizeDragPullEvaluatesWithoutScfFailure`: assert `evaluationFailureCount == 0` after the pull (retried failures can no longer hide) and keep the neighbor-relaxation assertions; verify the test fails if the retry storm is reintroduced (temporarily revert 2.1/2.2 and confirm failure, then restore)
- [x] 4.3 Add a regression that a held failing pull latches with the named recovery path within bounded ticks (seam-driven, tick-count bounded) instead of stalling silently; verify `QT_QPA_PLATFORM=offscreen ./bin/xtbenginetest` green

## 5. Full verification

- [x] 5.1 Run the full xtb + autoopt test set and the broader suite: `QT_QPA_PLATFORM=offscreen ctest --output-on-failure` in `build/` (or the xtb/autoopt subset with the same exit-code gate); all previously passing tests remain green
- [ ] 5.2 Confirm MSVC compatibility of touched code (no aggregate init of user-dtor classes, mutable-mutex conventions) and trigger the Windows installer workflow per AGENTS.md if shared code changed; watch both `build-installer` jobs green
- [x] 5.3 Update the exploration findings into the change: record final measured iteration counts and stall timings in design.md notes so the archive captures the evidence
