## 1. Engine budget change

- [x] 1.1 In `libavogadro/src/xtb/xtbengine.cpp`, replace the fixed drag-time SCF
  iteration constant (`kXtbInteractiveMaxIter = 20`) with an atom-scaled budget
  `20 + 2·numAtoms`, applied where the interactive `maxIter` is computed in
  `evaluateOnce()`; verify the steady-state (100) and release-elevated (200)
  budgets are untouched. Verify: build compiles and
  `QT_QPA_PLATFORM=offscreen ./bin/xtbenginetest interactiveTogglesAccuracy` (and
  `dragHoldDefersConvergence`) still pass.
- [x] 1.2 Fix the stale header comment on `currentAccuracy()` in
  `libavogadro/src/xtb/xtbengine.h` (says "0.2 interactive"; the constant is 0.1).
  Verify: comment matches the shipped constant; no behavior change.

## 2. Regression coverage at the user's scale

- [x] 2.1 Add a planar mid-size molecule builder (C/H/N layout, drawn bonds) to
  `libavogadro/tests/xtbenginetest.cpp`, following the existing `make*Molecule`
  builders. The regression uses a ~30-atom 2-(4-biphenylyl)pyridine analog
  (C16H13N). Verify: test compiles; the builder is used only by the new test.
- [x] 2.2 Add the mid-size drag regression test: GFN2 session from the relaxed
  analog, single-atom grab, pointer authored via live-molecule writes +
  `requestTick()` (GUI-path pattern of the existing drag tests), pull held at a
  strong out-of-plane stretch; assert zero `evaluationFailed` emissions and that
  a neighbor of the pulled atom moves toward it (bounded relaxation). Skips when
  the xTB runtime library is absent. Verify:
  `QT_QPA_PLATFORM=offscreen ./bin/xtbenginetest midSizeDragPullEvaluatesWithoutScfFailure`
  passes with the new budget and fails (evaluationFailed observed) if the budget
  is temporarily reverted to 20.

  Note: a gentler 1–2 Å pull is fully clamped by the bond-graph projection and
  converges even at 20 iterations, so the regression pulls the ipso carbon far
  out of plane (a pull the projection cannot fully clamp) to exercise the budget.
  The 21-atom 2-phenylpyridine molecule's drag-time SCF-difficulty cliff is a
  narrow, borderline knife edge at ~12 Å of out-of-plane pull, so the larger
  30-atom analog is used: its strained drag reliably needs more than 20 SCF
  iterations (the session freezes deterministically — "AutoOpt xTB evaluation
  failed" is observed and the test fails — when the budget is reverted to 20)
  yet converges within the 20 + 2*30 = 80 interactive budget (the drag keeps
  evaluating and relaxes the neighborhood).

## 3. Full-suite verification

- [x] 3.1 Run the full engine suite and the autoopt repro suite:
  `QT_QPA_PLATFORM=offscreen ctest --test-dir build -R "xtbenginetest|autooptreprotest" --output-on-failure`.
  Verify: all previously passing tests still pass (convergence timing may shift
  slightly with the larger interactive cap).
