# High Stakes physics and AI

The High Stakes backend owns road contact, handling, collision response and body
integration. Bullet supplies a kinematic query proxy for the car and dynamic
props. `NFS4Simulation` coordinates the recovered stages; the earlier Velocity
Bullet adapter has been removed. Bluv's
[Velocity implementation](https://github.com/e-rk/velocity/blob/master/core/car/handling_model_re.gd)
was the basis of the project's earlier handling integration.

## Simulation order

The queue follows `00445560`: road preparation and road/lane/lap bookkeeping,
driver controllers, road response and handling for each car, collisions, then
physical effects on even ticks. Position and orientation integrate every tick
after the queue. Collision callbacks observe both sides of an impact before
events are cleared. Race time and the random stream belong to the caller.

Predictive wheel queries (`00449960`) run after collisions for the next handling
step. They use the body basis, a 1/48-second prediction and asymmetric axle
offsets. These are distinct from the four road-response wheel points.

The CARP adapter selects manual or automatic ratios and efficiencies, retains
the 21 torque samples and floating-point brake curves, and derives drag, grip
loss and slip limits. Runtime tuning uses stock positions. Front brake bias is
clamped to 0.3..0.75. In the original descriptor table at `005bd414`, entry 30 is
lateral acceleration grip, entry 80 understeer gradient, entry 34 turning circle
radius and entry 47 spoiler function. Mass is the separate entry 2.

## Collisions and recovery

The pair solver projects bodies, samples contacts in source order, refines the
normal and separates overlap before applying `0045b4c0`'s impulse. It retains
mass shares, angular contact velocity, fixed-body handling and energy limits.
Candidate ordering matters because later contacts see the updated pose.

Roadside records retain their fixed-point position, radius, flags and global
state index. Race-owned breakable state is shared across duplicate block
references. The original response decides when a sign breaks; a generic dynamic
body supplies its visible tumbling. Animated scenery retains the original clock,
collision boxes and velocities.

Automatic recovery uses the ordered road search and placement rules. Collision
damage survives recovery and feeds suspension, tyre, aerodynamic and engine
parameters. Presentation interpolation is separate from this physical state.

## AI and race rules

`AIRaceSimulation` owns driver caches, lane footprints, orderings, timers and the
shared launch generator. Shared caches refresh before drivers run; each driver
publishes its footprint for later drivers. Decisions combine road suitability,
traffic, hazards, lane preference, following, passing and blocking. The policy
interface allows a replacement without changing handling or collision order.

Placed hazards use a sixteen-row window; moving hazards use fourteen. The
current row and far endpoint are excluded. Projection subtracts the road origin
and includes the vertical component of banked roads. Light obstacles can be
ignored, while repeated current-lane obstacles compound speed reductions.

Official race ranking is separate from AI vehicle order. Finished cars rank by
elapsed time; unfinished cars use progress and the earlier road-update tick.
`0052ae40` returns +1 for exact ties, so replacing its short-field sorting passes
with a comparator requiring strict weak ordering would change behaviour. The
ported path supports fewer than sixteen ranked entries; setup offers eight.

## Numerical reference and limits

The High Stakes 4.50 executable used for comparisons has SHA-256
`17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980`.
The x87 setup at `004f814d` selects 24-bit precision. Preserve expression order,
explicit rounding and binary64 constants in the recovered functions; compiler
reassociation and contraction can change their results.

Native tests exercise handling, contacts, damage, recovery and scheduling. The
`tools/nfs4/oracle_*.py` scripts compare individual routines and persistent traces
against the supplied executable. This is not proof of complete game equivalence:
non-default tuning, all race modes, spike effects and presentation behaviours are
not fully reproduced. Grid placement and post-impact prop trajectories are host
policies. See [race presentation](../RacePresentation.md) and
[rendering](../Rendering.md).
