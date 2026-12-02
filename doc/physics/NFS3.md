# NFS3 physics

`Physics/NFS3` owns road contact, handling, collisions and body integration for
compatible PC cars and tracks. Bullet holds a nonresponding transform/query
proxy for these cars; prop motion uses the shared Bullet world.

The CARP adapter preserves the 41 torque samples and the separate manual and
automatic ratio tables. Road queries use the original FRD/COL polygon ordering,
quantized normals, wall limits and surface flags. Contact preparation, handling
and collision response feed the fixed-step body integration. Opponent control
updates run on the simulation clock, not the render clock.

## Handling routines

Addresses below refer to the NFS3 PC executable at image base 00400000. The
function's scope is narrower than the complete simulation that calls it.

| Original address | Readable implementation | Scope |
| --- | --- | --- |
| `004a8a99` | `TorqueAtRPM` | All 41 samples, interpolation, endpoint clamps |
| `004a78d6` | `PreparePowertrain` | Untuned manual gearing and drag preparation |
| `004aaed1`, `004a9769` | `StepPowertrain` | Manual powertrain, RPM, wheelspin, overrun, airborne drag |
| `004a9bc4` | `StepInputs`, `RampSteering` | Input ramping; gear transitions/race-state overrides excluded |
| `004ad672` | `SlipRatio` | Inclusive 5 m/s cutoff |
| `004ad6eb`, `004967e0` | `SignedPlanarSpeed` | Piecewise planar magnitude and reverse sign |
| `004ad2e1` | `SteeringTurns` | Steering response; result in turns |
| `004abd9c` | `TireGripLoss` | Dry/rain/snow, including game flag `0x20` |
| `004ae5c2` | `DampLoadTransfer` | Load transfer damping |
| `004ae85b` | `DampLateralVelocity` | Per-tick lateral damping |
| `004ae98b` | `DampHandbrakeVelocity` | Per-tick handbrake/neutral damping |
| `004aab41` | `CalculateRoadGrip` | 16 surfaces, weather, downforce; collision lookup supplied by caller |
| `004aca4f`, `004ac3af`, `004ac094` | `ModelWheel`, `LimitWheelGrip`, `ModelHandbrakeWheel` | Wheel demand, braking, ABS, grip and skid state |
| `004ac994`, `004ac9dd` | `HandbrakeLateralScale` | Original exponential curve and intermediate rounding |
| `004a90a0` | `SelectAutomaticGear` | Gear selection; sound event excluded |
| `004aeffc`, `004ae79b`, `004af140` | Motion damping functions | Near-stop, burnout, neutral motion |
| `004aea88`, `004af254` | `DampTurningCircle`, `YawDemand` | Local yaw damping and axle demand |
| `004ad7a3` | `StepHandling` | Connected active-race, untuned manual/automatic handling stage; no position/contact integration |

## Numerical behaviour

`004955d4` executes `FNINIT`, saves the control word, clears bits `0x0f00`, and
loads it again. This selects **24-bit x87 precision and round-to-nearest**.
The test oracle sets `0x007f` before each call and restores a clean register
context between calls. `004955c8` restores the saved control word around external
operations. `004dfd56` temporarily rounds toward zero for integer conversion.

Recovered code uses binary32 arithmetic, explicit original expression ordering,
and disables floating-point contraction/reassociation in its own CMake target.
An algebraically equivalent `lerp`, an SSE fused multiply-add, or using 80-bit
arithmetic throughout changes outputs. The tests compare binary32 bits, not an
epsilon. Normal finite game inputs are the tested domain; these are not generic
NaN/infinity math APIs. The host must retain round-to-nearest. x87 retains its wide
exponent range between stores even at 24-bit precision. Native binary32 intermediate
underflow is not fully emulated: a connected steep-impact sequence first differs
at tick 466, by one subnormal bit in angular velocity near `9.7e-39`.

`NFS3Float.h` handles the rare double-rounding case in a binary32 value times a
binary64 constant. Original x87 multiplication rounds directly to 24 significant
bits. Computing a binary64 product and then casting can choose the other side of
a binary32 midpoint. An explicit double FMA recovers the residual for that case.
This is deliberate arithmetic, not permission for compiler contraction.

Notable original behavior that should not be “fixed” without evidence:

- Torque spacing is 256 RPM, not the NFS4 port's 500 RPM.
- Steering is measured in turns; angular units need an explicit adapter.
- Planar speed is a piecewise approximation, not `sqrt(x*x + z*z)`.
- Throttle changes by 16 per tick at default tuning. The CARP gas curves are not
  used by the recovered digital input path.
- Steering reversal first returns to zero, then ramps in the new direction.
- Steering magnitude uses `abs(steering + 1) / 128`.
- The upshift-delay branch raises RPM by subtracting a negative adjustment.
- Reverse over-speed drag retains the original asymmetric sign behavior.
- The powertrain target-RPM deadband is 125, not 500.

## Reference executable

The original English executable used by the comparison scripts has SHA-256
`07e987193ebeb4b30ac3912f90d8b98f2a34b37632dbad232ecfcea12fdb7c0a`.
The patched executable also checked has SHA-256
`240a083a78ac3b836f0bdf3fe643a1c6568c12eefa5a186a2f6edd808596dca6`.
Watcom register arguments are not always recovered correctly by a decompiler;
the assembly determines the call boundary used by the test bridges.

## Limits

Routine comparisons and native integration tests cover the implemented paths.
They do not prove full driving equivalence. Non-default tuning, assists,
complete event/reset behaviour and original NFS3 AI handling still need work.
The fallback driver supplies opponent controls. Prop tumbling uses host rigid
bodies, and extended x87 underflow differs in the steep-impact case described
above. Grid spacing is also an OpenNFS policy, described in
[race presentation](../RacePresentation.md).
