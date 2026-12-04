## MODIFIED Requirements

### Requirement: Failed evaluations are contained deterministically
When an xTB singlepoint evaluation fails — the library reports an error for the
evaluation, or it returns non-finite energy, gradient, or coordinates — the
session SHALL NOT publish that tick's coordinates and the write-back SHALL NOT
apply them to the live molecule. The session SHALL stop requesting further
evaluations for the current phase and SHALL surface the failure in the on-screen
status with the library's diagnostic (or a non-finite-result diagnostic). The
application SHALL NOT crash, present corrupt geometry, or retry the failed
evaluation on subsequent ticks of the same phase; starting a new session (Stop
and Start, or a live-molecule edit that re-establishes the session) is the
recovery path.

Containment SHALL observe every failed evaluation, not only the ones that reach
the session latch:

- An elevated-settings retry performed within the same tick (the existing
  bounded recovery for drag-time failures) SHALL count the failure it recovers
  the same as an unrecovered failure. A retry-recovered evaluation SHALL NOT be
  invisible to containment.
- The failed-evaluation count SHALL be visible in the on-screen status while it
  is nonzero (scoped to the current drag where applicable) and SHALL feed the
  same deferred containment latch as unrecovered failures: failures increment
  the latch counter, successful evaluations reset it, and reaching the
  threshold engages the latch deterministically.
- A failed first (baseline) evaluation of a phase — for example at a transient
  mid-stroke drawing geometry — SHALL count toward the same latch. The session
  SHALL NOT skip ticks indefinitely on a persistently failing baseline without
  engaging containment.
- Elevated-retry work SHALL be bounded per tick: a tick SHALL perform at most
  one elevated retry regardless of how many trial evaluations it runs, and a
  line search SHALL stop at the first failed trial evaluation instead of
  re-attempting the same failing geometry at further-shrunk steps within the
  same step.

#### Scenario: SCF failure mid-session
- **WHEN** a self-consistent-field evaluation fails during a running session
  (for example, after dragging a bond apart into a dissociated geometry)
- **THEN** the molecule does not receive garbage coordinates, the failure is
  named in the on-screen status, and CPU use returns to idle for the phase
  instead of evaluating forever

#### Scenario: Non-finite result never reaches the molecule
- **WHEN** an evaluation returns non-finite energy, gradient, or coordinates
- **THEN** no published snapshot carries them and no write-back applies them to
  the live molecule

#### Scenario: Session restarts cleanly after a contained failure
- **WHEN** the user stops and starts a session after a contained evaluation
  failure (or an edit re-establishes the session)
- **THEN** the new phase evaluates normally from the current molecule

#### Scenario: Retry-recovered drag failure is counted and visible
- **WHEN** a drag-time evaluation fails but the same-tick elevated retry
  recovers it into a finite result
- **THEN** the failure is counted (visible as a nonzero evaluation-failure
  count in the on-screen status while it is nonzero), and repeated failures
  advance the deferred containment latch exactly as unrecovered failures do

#### Scenario: Failed baseline cannot skip forever
- **WHEN** the baseline evaluation of a phase fails on consecutive ticks (for
  example a cold baseline at a transient mid-stroke drawing geometry)
- **THEN** the failures count toward the containment latch, the latch engages
  after the bounded threshold with the recovery path named in the on-screen
  status, and an edit that re-establishes the session clears it

#### Scenario: Retry bounding is independent of line-search trials
- **WHEN** a drag-time optimization step runs a line search in which trial
  evaluations fail
- **THEN** the line search stops at the first failed trial (no further shrunk
  retries of the same failing geometry within that step), the tick performs at
  most one elevated retry, and the tick's worst-case cost is bounded
  independently of the line-search trial count

### Requirement: Interactive performance adapts to interaction state
During an xTB session, evaluation quality SHALL adapt to the user's interaction: while
an atom is being dragged, the backend SHALL evaluate singlepoints at an accuracy
setting that is no stricter than the steady-state setting under the backend's own
accuracy semantics (a stricter SCF convergence threshold or a heavier integral
cutoff during drags is not a reduction), with a bounded self-consistent-field
iteration count that scales with the molecule's atom count, so the pulled
structure relaxes responsively and drag-time evaluations on mid-size molecules
converge instead of tripping the failed-evaluation containment
path; when the drag ends, the backend SHALL restore its full-quality accuracy
and iteration settings before subsequent ticks. While a drag is in flight, the
session SHALL NOT enter an idle state: neither the convergence idle (the
convergence threshold being reached on the drag-masked gradient) nor the
evaluation-cap idle SHALL stop per-tick evaluation while the pointer holds or moves
the atom. The converged idle
state SHALL be deferred until the drag ends, and the evaluation counter SHALL NOT
accumulate across the session's drags in a way that idles an active drag. A
pointer-authored movement of a dragged atom SHALL register with the worker on the next
loop pass — not merely on the next pacing-timer tick — so the drag latency on a
timer-bound backend is bounded by the evaluation cost rather than gated by the pacing
interval. Tick requests SHALL collapse while a requested evaluation is still in flight,
so a faster tick cadence (or a pointer-driven tick) neither queues unbounded work nor
overruns the worker. The number of xTB worker threads SHALL be configurable, SHALL
default to an automatic choice derived from the machine's hardware, and SHALL take
effect when a session starts. The GUI thread SHALL remain responsive — camera rotation
and dragging stay fluid — throughout an xTB session, including sessions on molecules
large enough that a single evaluation is slow.

A held or moving pull SHALL NOT stall the worker for a duration that grows with
the line-search trial count: a drag-time tick whose trial evaluations fail SHALL
end its line search at the first failure, and its elevated-retry work SHALL be
bounded to one attempt per tick (see the failed-evaluation containment
requirement), so the worst-case per-tick stall stays bounded and the felt
behavior is a brief hiccup, not a freeze.

#### Scenario: Drag relaxes responsively, release restores quality
- **WHEN** the user drags an atom in an xTB session on a mid-size molecule and then
  releases it
- **THEN** during the drag the surrounding structure visibly relaxes around the
  pulled atom without multi-second stalls, and after release the session continues
  evaluating at full quality (energies converge per the convergence requirement)

#### Scenario: A moderate pull on a mid-size molecule evaluates without SCF failures
- **WHEN** the user grabs an atom of a mid-size molecule (for example the
  ~30-atom 2-(4-biphenylyl)pyridine analog, or a roughly twenty-atom
  2-phenylpyridine) in a running GFN2-xTB session and pulls it far enough that
  the strain on its bonds exceeds what the bond-graph projection can fully clamp
  (the ring neighbors are themselves constrained and cannot follow the pull),
  holding and moving the pointer there while the session ticks
- **THEN** no singlepoint evaluation during the pull fails — whether or not a
  same-tick retry recovers it (the on-screen evaluation-failure count stays
  zero): drag-time evaluations converge the SCF within the atom-scaled
  iteration budget, the neighborhood keeps relaxing around the pull, and the
  failed-evaluation containment latch (deferred or engaged) is not reached
  during the pull

#### Scenario: Holding a stretched pull does not idle the session
- **WHEN** the user grabs an atom in a running xTB session, pulls it to a stretched
  position, and holds it there for longer than the surrounding structure needs to
  relax (the convergence threshold is reached on the free atoms)
- **THEN** the session does not stop evaluating while the drag is still active: the
  free atoms keep responding to subsequent pointer movement within a bounded number
  of ticks, and no converged idle is declared until the drag ends

#### Scenario: A long continuous drag past the evaluation cap keeps evaluating
- **WHEN** a single continuous drag lasts longer than the session's evaluation-cap
  budget would cover
- **THEN** the drag does not freeze partway through: evaluation continues for the
  remainder of the drag, and the cap idles the session only after the drag ends

#### Scenario: Release converges normally after an active drag
- **WHEN** the user releases a drag on a geometry that is genuinely at equilibrium
- **THEN** the session reaches the converged idle state as usual after release, so
  the deferred idle does not change where the session ends up

#### Scenario: Pacing does not gate relaxation on a small molecule
- **WHEN** an xTB session runs on a small molecule whose singlepoint evaluation is
  much cheaper than the pacing interval, from a distorted geometry that has not
  converged
- **THEN** evaluations proceed back-to-back at the pacing rate rather than waiting
  idle between sparse ticks: the relaxation rate is bounded by the evaluation cost,
  not by GUI pacing, and pointer movement during a drag registers with the worker
  within at most a couple of frames

#### Scenario: Pointer move registers without waiting the pacing interval
- **WHEN** an xTB session runs on a backend whose singlepoint evaluation is much
  cheaper than the pacing interval (a timer-bound backend) and the user moves a
  dragged atom
- **THEN** the movement registers with the worker on the next loop pass rather than on
  the next pacing-timer tick, so the drag latency is bounded by the evaluation cost
  rather than gated by the pacing interval

#### Scenario: Faster pacing leaves idle and capped sessions idle
- **WHEN** a session reaches its convergence threshold or its evaluation cap
- **THEN** evaluation stops and CPU use returns to idle exactly as before the pacing
  change: collapsed tick requests neither resume a latched session nor accumulate
  work, and a later drag resumes optimization as specified above

#### Scenario: Thread setting takes effect at session start
- **WHEN** the user configures a specific xTB thread count (or the automatic default
  picks the machine's core count) and starts a session
- **THEN** the session's evaluations use that thread budget, observable in the
  worker's CPU use, without any restart of the application

#### Scenario: Camera stays fluid during a slow evaluation
- **WHEN** an xTB session runs on a molecule whose singlepoint evaluation takes on
  the order of a second and the user rotates the camera during it
- **THEN** rotation stays interactive and the display continues presenting (no blank
  frames, no input freeze), per the thread-confinement and rendering requirements

#### Scenario: Failing trials end the step instead of stalling the tick
- **WHEN** a drag-time line search encounters a trial evaluation whose SCF fails
  while the pointer holds a hard pull on a mid-size molecule
- **THEN** the step ends at that failure (the tick publishes no new coordinates for
  the failed step), the failure is counted and visible per the containment
  requirement, and the worker returns to its loop within a bounded time instead of
  re-evaluating further shrunk trial geometries of the same step
