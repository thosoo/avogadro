## MODIFIED Requirements

### Requirement: Interactive performance adapts to interaction state
During an xTB session, evaluation quality SHALL adapt to the user's interaction: while
an atom is being dragged, the backend SHALL evaluate singlepoints at reduced accuracy
with a bounded self-consistent-field iteration count that scales with the molecule's
atom count, so the pulled structure relaxes responsively and drag-time evaluations on
mid-size molecules converge instead of tripping the failed-evaluation containment
path; when the drag ends, the backend SHALL restore its full-quality accuracy
and iteration settings before subsequent ticks. While a drag is in flight, the session
SHALL NOT enter an idle state: neither the convergence idle (the convergence threshold
being reached on the drag-masked gradient) nor the evaluation-cap idle SHALL stop
per-tick evaluation while the pointer holds or moves the atom. The converged idle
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
- **THEN** the drag-time evaluations converge the SCF within the atom-scaled
  iteration budget: no evaluation is reported as failed, the neighborhood keeps
  relaxing around the pull, and the failed-evaluation containment latch (deferred or
  engaged) is not reached during the pull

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
