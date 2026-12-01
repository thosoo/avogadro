## Why

On mid-size molecules (~20+ atoms, e.g. 2-phenylpyridine) a drag during a running
GFN1/GFN2-xTB session stalls instead of relaxing: the drag-time SCF budget is a fixed
20 iterations, and a library probe against `libxtb.so.6.6.1` shows a strained 21-atom
drag geometry needs ~25 — so line-search trials fail SCF, every failure pays a
destroy-and-recreate of all four xTB objects plus a cold full-accuracy retry
(~0.5–1.5 s per failed trial), and the pull reads as frozen. Small molecules pass
their tests because strained 7-atom geometries converge well under 20 iterations;
the failure cliff appears right around the molecule sizes users actually pull on.

## What Changes

- Scale the drag-time SCF iteration budget with molecule size (atom-scaled, replacing
  the fixed `kXtbInteractiveMaxIter = 20`), so drag-time evaluations on mid-size
  molecules converge instead of tripping the failed-evaluation containment path.
- Leave the interactive accuracy reduction (0.1) in place: the probe measured no
  speed or energy difference between accuracy 0.1 and 1.0 at 21 atoms, so there is
  no evidence yet to justify removing the reduction (revisit with a larger-molecule
  probe if drag cost ever matters at 100+ atoms).
- Add regression coverage at the user's scale: a ~30-atom drag test asserting a
  moderate pull completes with zero failed evaluations.

## Capabilities

### New Capabilities

<!-- none -->

### Modified Capabilities

- `auto-optimize-interaction`: the "Interactive performance adapts to interaction
  state" requirement's drag-time evaluation quality is sharpened — the bounded
  drag-time SCF iteration count SHALL scale with atom count so a moderate pull on a
  mid-size molecule evaluates without SCF-failure stalls; adds a mid-size drag
  scenario pinning that behavior.

## Impact

- `libavogadro/src/xtb/xtbengine.{h,cpp}`: the drag-time SCF iteration budget
  constant and its application in `evaluateOnce()`.
- `libavogadro/tests/xtbenginetest.cpp`: new mid-size drag regression test.
- No changes to the tether, bond-graph projection, convergence thresholds,
  failure containment semantics, or the GUI tool.
