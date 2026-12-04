## Context

The wedge mechanics, from the investigation recorded in the exploration (see
proposal.md for motivation):

- Every xTB call in the session funnels through `XtbEngine::evaluateOnce()`.
  On a failed drag-time evaluation (`di >= 0`) it runs the design-D8 recovery:
  `destroyObjects()` → `createObjects()` → `loadMethod()` → one cold
  full-accuracy SCF (≤200 iterations). The archived Dec 1 probe measured that
  cycle at ~0.5–1.5 s under load. It emits only a `qWarning` — no signal, no
  counter.
- The L-BFGS line search (`LBfgs::step` in `lbfgs.h`) runs up to
  `kMaxShrink = 20` Armijo shrinks per step and re-evaluates at each shrink;
  when none is accepted it takes a small fallback step and **accepts it
  unconditionally**, including a NaN result. So one drag-time step can hit the
  fail+recreate cycle up to ~21 times, and a fully-failing fallback poisons
  the accepted energy/gradient state.
- The deferred containment latch (D9) counts NaNs that reach the tick loop.
  Retry-recovered failures never do (the retry returns finite results), and
  the baseline path (`if (isnan(m_energy)) continue;`) skips without counting.
  In production the latch is therefore nearly unreachable — the observable
  failure mode is a silent multi-second-per-tick stall, i.e. the wedge.
- `kXtbInteractiveAccuracy = 0.1` is inverted relative to xtb semantics
  (`scfconv = 1e-6·acc`, `intcut = 25 − 10·log10(acc)` in the vendored xtb
  6.7.1 source): 0.1 means a 10× tighter SCF threshold and an inflated
  integral cutoff. Measured on the 21-atom 2-phenylpyridine geometry (xtb
  6.6.1 CLI, GFN2): relaxed 11→13 iterations, pulled 19→24, compressed 27→30
  — a consistent ~20–30% budget penalty during drags.
- The flagship regression `midSizeDragPullEvaluatesWithoutScfFailure`
  deterministically logs real SCF failures during the drag and passes anyway:
  its invariant (`failCount == 0`) counts only *surfaced* signals, and
  retried failures never surface.

Constraints that shape the design: the GUI thread never locks the engine's
object mutex after setup; containment, HUD, quiesce, and drag-authority
semantics from the auto-optimize-interaction spec must be preserved; the
same-tick elevated retry is the sanctioned recovery for strained release
geometries and must survive in bounded form; force-field backends are
untouched.

## Goals / Non-Goals

**Goals:**

- Bound the worst-case cost of one drag-time tick independent of the
  line-search trial count: stop the search at the first failed trial, allow
  at most one elevated retry per tick.
- Make every failed evaluation — recovered or not — count into the deferred
  containment latch and show in the on-screen status while nonzero.
- Make the drag-time accuracy setting semantics-clean (no stricter than
  steady state) and re-fit the atom-scaled budget against measured iteration
  counts.
- Give the regression suite an invariant that sees retried failures.

**Non-Goals:**

- Redesigning the line search beyond the failure path (trust cap, Armijo
  constants, and multi-step drag catch-up stay as they are).
- Changing tether, bond-graph projection, pacing, write-back, or drag
  authority semantics.
- Raising the deferred-latch threshold or changing its recovery wording.
- Tuning OMP thread defaults (separate concern, noted for later).
- Force-field backends.

## Decisions

**D1 — Stop the line search at the first failed trial; never accept a failed
fallback point.** After each Armijo trial, a failed evaluation ends the search
for that step (`LBfgs::step` returns "step failed" without accepting). The
small-step fallback runs at most once per step and is accepted only if its
evaluation succeeds; a failed fallback leaves the accepted point untouched.
Worst case per step becomes 2 evaluations after a failure instead of ~21.
Rationale: shrinking by 0.5^k barely moves a geometry that is already
trust-capped to 0.25 Å, so trial 2 almost certainly fails like trial 1 while
re-paying the same SCF cost; the fallback small step (1e-3·|g|⁻¹) is the one
shrink that plausibly escapes an awkward geometry, so it survives.
Alternative considered — keep shrinking but drop the elevated retry during
trials: rejected, because the recreate cycle itself is the dominant cost and
per-trial failures would still burn it.

**D2 — Failure accounting lives in `evaluateOnce()`, the single funnel.**
Every failed singlepoint increments an engine-level failure counter there,
whether the caller is the baseline, an Armijo trial, or the fallback — and
whether or not the same-tick elevated retry recovers it. The counter feeds the
existing deferred-latch threshold; the reset is tick-granular: a worker pass
containing zero failed evaluations resets the counter (this is the refinement
of the spec's "successful evaluations reset it" — a retry-recovered evaluation
does not reset the counter its own failure just incremented, otherwise the
held-pull storm could never latch). A pointer-authored move still resets the
streak, preserving the D9 recovery contract. Baseline failures during an
active drag thereby count and latch boundedly; non-drag failures keep their
existing immediate-latch path unchanged. Alternative considered — counting in
the tick loop from NaN propagation: rejected, it is exactly the channel the
retry closes and would leave trial-level failures invisible again.

**D3 — One elevated retry per tick.** `evaluateOnce()` keeps the D8
destroy/recreate + cold full-accuracy retry, gated by a per-tick flag the run
loop clears at the top of each pass. The first failed evaluation in a tick
retries; later failures in the same tick report directly. Rationale: the retry
is the recovery that makes strained release geometries converge; once per tick
keeps its cost (≤ ~1.5 s) bounded and removes the 10–30 s storm.
Alternative considered — retry on freshly created objects only (no destroy):
the C API has no error-clear call and a fatal error poisons the calculator
heap, so the recreate discipline must stay.

**D4 — Drag-time accuracy becomes 1.0 (semantics-clean); the knob stays.**
Replace `kXtbInteractiveAccuracy = 0.1` with the steady-state value. The
spec's "no stricter than steady state" is then satisfied exactly, the ~20–30%
iteration penalty disappears, and "reduced accuracy" during drags is expressed
by what actually bounds cost: the atom-scaled iteration budget. Re-measure the
awkward-class iteration counts (the 30-atom ipso-carbon pull) at acc 1.0 to
confirm the budget still contains them; if the measurements show drags need a
genuinely looser setting, the constant is the single knob (candidate values
>1.0, e.g. 2–3, loosen `scfconv`/`intcut` monotonically). The release path
already runs at 1.0 and is unchanged. Alternative considered — retune to a
looser value immediately: deferred behind the measurement task to avoid
trading gradient noise for speed without evidence.

**D5 — The engine publishes the failure count; the test asserts on it.**
`XtbEngine` exposes the failed-evaluation count (const accessor for headless
tests; a small signal or member the tool reads for HUD). The HUD status line
shows it while nonzero, scoped to the active drag like the bond-strain text,
cleared when the counter resets. The mid-size pull regression asserts
`evaluationFailureCount == 0` — retried failures can no longer hide.
Alternative considered — only a signal: a count survives multi-failure ticks
and is directly assertable.

**D6 — Test-seam arithmetic stays deterministic.** The D9d failure-injection
seam bypasses `evaluateOnce`, so its ticks keep counting through the same
latch counter the funnel feeds; seam tests are updated for tick-granular
reset semantics, not for a new channel.

## Risks / Trade-offs

- [Strained geometries where only a much smaller trial would converge now end
  the step at trial 1] → The per-step fallback and the per-tick elevated
  retry remain; the deferred latch (threshold 4, pointer-move reset) is the
  backstop. Net behavior for genuinely recoverable geometry is one hiccup +
  retry instead of a 20-trial storm.
- [Retry-recovered storms now latch after 4 ticks where they previously ran
  indefinitely] → That is the intended containment: a held unconvergeable
  pull gets a named failure with the recovery path instead of a silent
  freeze. Surface the latch message unchanged.
- [Accuracy 1.0 drags change drag-time gradient quality/iteration counts] →
  Physics suite (water geometry, ethane floor bars) plus the mid-size pull
  regression gate the change; the constant is one line to revisit.
- [Tick-granular latch reset can latch a pull that oscillates
  fail/recover on consecutive ticks] → The threshold (4) and pointer-move
  reset keep interactive recovery: any real pointer movement clears the
  streak, so latching requires a held, genuinely unconvergeable geometry.
- [HUD count churn during heavy drags] → The count is scoped, cleared on
  reset, and rendered through the existing paint path that already carries
  bond-strain text.

## Migration Plan

Single PR on the xTB engine + tool + tests; no data or API migrations. All
changes are in-process behavior constants and control flow; rollback is
`git revert`. CI legs to watch: Qt6 (Linux + ASan) and the Windows installer
job (`autooptreproTest` and the xtb suites run there).

## Measured (task 3.2 / 5.3)

Static xtb 6.7.1 CLI, GFN2, acc 1.0, on the reconstructed 30-atom
2-(4-biphenylyl)pyridine analog (ipso C7 pulled out of plane), `--iterations 200`:

- Relaxed (0 Å pull): **20 SCF iterations**.
- Moderate 6 Å pull: **85 SCF iterations** (well past the 20-iteration base, so
  the atom-scaled budget is exercised; the drag-time geometry with the
  bond-graph projection converges within the 20 + 2·30 = 80 budget and records
  **0 failed evaluations**).
- Extreme 12 Å pull: **45 SCF iterations** statically, but the *dynamic*
  drag-time geometries (transient, in flux while the neighborhood relaxes)
  exceed 80 and record **4 failed evaluations** (3 recovered by the per-tick
  elevated retry; 1 surfaced).

## Open Questions (resolved)

- Whether to raise the budget base or introduce a genuinely looser drag
  accuracy (2–3) for the awkward class: **resolved by the measurements —
  neither.** The static awkward class converges within 45–85 iterations at
  acc 1.0; the dynamic 12 Å drag has genuine transient failures that a larger
  budget (260) or a looser accuracy (3.0) do not eliminate (3–4 failures
  remain). Those are the containment case (per-tick retry + deferred latch),
  not a budget/accuracy problem. The atom-scaled budget (`20 + 2·numAtoms`)
  stays, the interactive accuracy stays 1.0, and the
  `midSizeDragPullEvaluatesWithoutScfFailure` regression uses the *moderate*
  6 Å pull (the spec scenario's "moderate pull") which evaluates with zero
  failures; the 12 Å extreme is covered by the retry-bound and containment
  tests.
