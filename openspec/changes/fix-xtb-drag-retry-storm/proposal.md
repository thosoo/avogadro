## Why

Mid-size molecules (the ~21-atom 2-phenylpyridine class) still wedge xTB sessions
during optimization and pulling/drawing. Investigation traced the wedge to a
silent retry storm, not the failure latch the December fix targeted: drag-time
SCF failures occur in production paths (the flagship regression test
deterministically logs "Self consistent charge iterator did not converge" while
passing), and every failed drag evaluation pays a destroy/recreate + cold
full-accuracy SCF retry (~0.5–1.5 s under load) that the line search can repeat
up to 20 times per step. A held pull can stall the worker for tens of seconds
with no HUD feedback, no surfaced signal, and no latch — because the retry
recovers every trial into a finite result, none of the containment machinery
the spec describes ever observes the failure.

## What Changes

- **Bound the drag-time retry cost.** A failed evaluation inside the L-BFGS
  line search stops the search immediately (an SCF failure at trial 1 predicts
  trial 21); the elevated-settings retry runs at most once per worker tick,
  not once per line-search trial.
- **Make retry-recovered failures visible and counted.** The engine exposes a
  counter of drag-time evaluation failures (including those the retry
  recovered); the on-screen status reports it, and it feeds the existing
  deferred-latch threshold so containment sees what production hits.
- **Close the baseline silent-skip.** A failed cold baseline evaluation (for
  example at a mid-stroke drawing geometry) counts toward the deferred-latch
  threshold instead of skipping forever without counting, signaling, or
  latching.
- **Re-tune the interactive accuracy constant.** xtb's accuracy semantics are
  inverted relative to the engine's assumption (0.1 = 10× tighter SCF
  threshold + inflated integral cutoff, i.e. costlier and stricter, not
  "reduced accuracy"). The drag-time setting becomes genuinely looser or 1.0,
  with the awkward-class iteration counts re-measured against the
  atom-scaled budget.
- **Strengthen the regression invariant.** The mid-size pull test asserts no
  failed evaluations *occurred* (engine-exposed counter), not merely that none
  were *surfaced* as signals.

## Capabilities

### New Capabilities

(none)

### Modified Capabilities

- `auto-optimize-interaction`: The failed-evaluation containment and
  interactive-performance requirements change: drag-time evaluation failures
  (including retry-recovered ones) are counted and surfaced, per-tick retry
  work is bounded independent of line-search trial count, failed baselines
  count toward containment instead of skipping indefinitely, and the
  drag-time evaluation quality setting reflects the library's actual accuracy
  semantics. A new scenario pins the strong reading of "evaluates without SCF
  failures": no failed evaluation may occur, whether or not a retry recovered
  it.

## Impact

- `libavogadro/src/xtb/xtbengine.cpp` — `evaluateOnce()` retry path (per-tick
  bounding), run-loop baseline failure handling, new failure counter + signal.
- `libavogadro/src/xtb/lbfgs.h` — line-search trial failure handling (stop on
  first failed evaluation; do not accept NaN fallback points).
- `libavogadro/src/xtb/xtbengine.h` — counter/signal declarations.
- `libavogadro/src/tools/autoopttool.cpp` — HUD status line shows the
  drag-failure counter.
- `libavogadro/tests/xtbenginetest.cpp` — regression invariant strengthened;
  deferred-latch seam tests updated for the counting change.
- No API or file-format changes; no dependency changes. Behavior is scoped to
  xTB backends; force-field backends are untouched.
