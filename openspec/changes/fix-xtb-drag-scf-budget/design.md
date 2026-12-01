## Context

During an xTB drag, every trial evaluation runs at the interactive SCF settings:
accuracy 0.1, `kXtbInteractiveMaxIter = 20` iterations (xtbengine.cpp). A failed
drag-time evaluation is retried once at full settings on freshly recreated xTB
objects (accuracy 1.0, 200 iterations) before the tick reports failure; failures
defer-latch only after 4 consecutive held-still failures. A library-level probe
(direct `libxtb.so.6.6.1` calls, 21-atom planar 2-phenylpyridine analog, single atom
pulled in 0.5 Å steps) established:

- A 2.0 Å pulled geometry fails SCF at 20 iterations and converges at 25 — the
  budget, not the accuracy, is the binding constraint (`acc0.1/it20` and
  `acc1.0/it20` fail identically).
- Accuracy 0.1 vs 1.0 at 21 atoms: identical energies, no speed difference.
- Each failed trial costs a destroy/recreate + cold full-accuracy SCF
  (~0.5–1.5 s), which is what makes a pull look frozen.
- Small molecules converge under 20 iterations even when strained; the cliff is
  ~20 atoms. This matches the user report (2-phenylpyridine) and the passing
  ≤8-atom test suite.

## Goals / Non-Goals

**Goals:**
- Drag-time evaluations on mid-size molecules converge the SCF within the
  interactive budget; the failure/retry path becomes the rare backstop it was
  designed to be.
- No cost added to healthy ticks: a converged SCF stops at convergence, so a
  larger iteration cap only lengthens the worst case, never the typical case.

**Non-Goals:**
- Removing the interactive accuracy reduction (no evidence it costs anything at
  the probed scale; re-evaluate only if drag cost matters at 100+ atoms).
- Changing the tether, bond-graph projection, convergence thresholds, deferred
  latch, or release-path semantics.
- Fixing the separate selection-drag question (dragging a selected *fragment*
  currently re-baselines every tick via `adoptExternalPositions`); that is a
  distinct interaction-semantics issue, only suspected — not confirmed by this
  investigation. If the user reports fragment drags freezing entirely, file a
  follow-up change.

## Decisions

- **D1 — Atom-scaled interactive SCF budget.** Replace the fixed
  `kXtbInteractiveMaxIter = 20` with `20 + 2·numAtoms` (≈62 at 21 atoms, 26 at
  water). Rationale: the probe's bisect shows 25 suffices at a 2 Å pull; 2/atom
  gives margin for heavier pulls and larger systems while staying bounded.
  *Alternatives considered:* fixed raise to 60 (no headroom rationale across
  sizes); warm-starting the SCF guess across evaluations (depends on library
  internals the C API does not expose; destroy/recreate paths reset it anyway);
  adaptive budget with early abort (complexity without evidence of need).
- **D2 — Keep the accuracy adaptation unchanged.** The probe measured no
  difference at 21 atoms, and the header/documentation already disagree about the
  constant's value (comment says 0.2, constant is 0.1); fix the stale comment to
  say 0.1, change nothing else. *Alternative considered:* dropping the reduction
  entirely — rejected for now; screening effects only appear at larger scales
  than probed.
- **D3 — Regression test at the user's scale.** Add an engine-level test (pattern:
  existing drag tests in `xtbenginetest.cpp`) building a ~30-atom planar
  2-(4-biphenylyl)pyridine analog (C16H13N), GFN2, driving a single-atom pull the
  way the GUI does (press → pointer moves via live-molecule writes +
  requestTick), asserting zero `evaluationFailed` emissions and that the
  neighborhood relaxes. Skips when the xTB runtime library is absent, like the
  other physics tests. The pull must strain the dragged atom's bonds past what
  the bond-graph projection can fully clamp (the ipso carbon pulled far out of
  the molecular plane): a gentler 1–2 Å pull is fully clamped by the projection
  and the SCF converges even at the old budget of 20, so it cannot discriminate
  the budget. The probe's 2 Å result (library-level, cold SCFs, no projection)
  does not transfer in-engine, where the projection redistributes strain onto
  the non-dragged atoms and the calculator is reused across trials (warm SCF
  guesses). The 21-atom 2-phenylpyridine molecule's drag-time SCF-difficulty
  cliff is a narrow knife edge at ~12 Å of out-of-plane pull (only the 12 Å pull
  is awkward, and it is borderline — run-to-run nondeterminism picks whether the
  neighborhood settles back into the SCF-converging region before the deferred
  latch engages), so the larger analog is used instead: its strained drag
  reliably needs more than 20 SCF iterations (fails deterministically at the
  reverted budget of 20) yet converges within the 20 + 2*30 = 80 interactive
  budget, giving a wide discriminating band instead of the knife edge.
- **D4 — Where the budget applies.** Only the drag-time (interactive) budget
  changes. The steady-state budget (100), release-elevated budget (200), and the
  retry-at-elevation trigger stay as shipped; the retry remains the containment
  backstop for genuinely awkward geometries.

## Risks / Trade-offs

- [Larger cap lets a pathological drag-time SCF burn more iterations before
  failing] → Bounded by the cap itself (≈62 at 21 atoms; a 200-atom molecule
  caps at 420 iterations, still one SCF, not a loop) and the existing retry/latch
  containment bounds what happens after failure.
- [Slower perceived drag on very large molecules because each SCF does more work
  before failing] → Failures were already more expensive (destroy/recreate +
  cold retry); the cap change strictly reduces expected cost per tick.
- [Probe evidence is one geometry class on one library build] → The regression
  test pins the user-reported class; the deferred-latch path still covers
  anything the budget cannot rescue.

## Migration Plan

Single-commit code change plus test; no configuration, data, or packaging
migration. Rollback is reverting the commit.

## Open Questions

- None. (The selection-drag fragment question is explicitly deferred as a
  non-goal; it does not affect this change's specs or tasks.)
