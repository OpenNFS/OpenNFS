# Rendering

The classic path uses the imported textures, vertex lighting and sky data. The
modern path adds a directional daylight key, material highlights, headlights
and local lights. Day/night and weather are fixed by race setup. Direct sunlight
follows the selected sky metadata; night and weather variants retain authored
lighting without a moving daytime shadow. Shadows affect direct sunlight only.
Cascade footprints are stable, texel-snapped and include offscreen casters.

Texture arrays pad each layer from its own edge texels and build mipmaps without
mixing that layer with unused padding. Modern filtering uses trilinear
minification and supported anisotropy; classic filtering remains nearest.
Transparent colour keys must have RGB cleared before filtering to avoid fringes.

## Track texture orientation

NFS4 FRD bits 2..3 select four rotations. Bit 3 is not a separate
vertical-inversion flag. Bits 4 and 5 mirror U and V after rotation.
The original drawing order assigns the four UV pairs to vertices 1,0,3,2.
`NFS4::TextureCoordinates` converts these flags to ordinary UVs in LibOpenNFS;
the engine does not interpret FRD flags.

References: [T3ED's MakeWrap](https://github.com/akw0088/T3ED/blob/master/TrackView.cpp)
documents the rotation field;
[TailsLab's executable-derived mapping](https://github.com/AndyGura/tailslab/blob/main/serializers/maps.py)
identifies the UV table and polygon submission order. T3ED uses a different
bitmap-coordinate convention, so its base corner coordinates cannot be copied
directly into the top-down FSH upload path.

## Texture sequences

NFS3's animated-polygon bit is `0x04`; the following byte contains a frame count
in its low three bits and ticks per frame in its upper five. Frames refer to
successive FRD texture records, which need not reference consecutive QFS images.
NFS4's animation byte uses the same count/interval encoding but advances through
consecutive texture slots. The loaders convert both to generic texture frames
with explicit UVs and seconds per frame. Reference for NFS3:
[the Unity importer's animation decoding](https://github.com/dmartin13/nfs3-unity-importer/blob/master/Assets/NFS3Importer/Scripts/NFS2UnityParser.cs).

GPU index/UV buffers advance with track presentation time, including on static
road meshes. Material splitting preserves the sequences. NFS3 road chunks now
own separate triangles instead of carrying earlier chunks into later meshes.
This also prevents duplicated static geometry from covering an animation.

NFS4 scrolling UV effects are not decoded as frame sequences and remain unsupported.

## Scenery

NFS3 keyframes are converted to generic positions and rotations in LibOpenNFS.
Playback uses elapsed time at a 64 Hz asset clock, interpolates between frames,
and refreshes world bounds before culling. It also advances during the grid
camera sequence. NFS4 keeps its recovered animation sampler; its scene clock
works with Bullet cars as well as the original physics. Animated meshes
start at their first frame rather than interpreting animation-header bytes as
a world position. Material splits share the same animation pose.

FSH/QFS `<additive>` attachments select emissive geometry. Mixed meshes are
split in LibOpenNFS, including the road chunks containing HS bridge rays.
The renderer draws these after opaque cars/scenery, with additive blending,
depth testing, no depth writes or shadow casting, and fog attenuation. This
does not infer material properties from collision flags. The attachment's
meaning is also documented by the [NFS3 Unity importer's texture loader](https://github.com/dmartin13/nfs3-unity-importer/blob/master/Assets/NFS3Importer/Scripts/NFSData/FSHQFS/TextureLoader.cs).

NFS3 knockable objects receive persistent convex collision meshes centered on
their geometry. Original-physics cars have separate kinematic prop colliders;
Bullet supplies the prop motion and ground contact. NFS4 references are matched
to authored object origins, consuming distinct IDs for coincident objects.
Its original roadside state decides when a sign breaks; the visible body then
unanchors and tumbles. Original car collision response remains in its solver.

The shared 100 kg prop mass and post-impact tumbling are host approximations,
not recovered original prop trajectories. NFS3 quaternion interpolation is
normalized slerp, rather than a claim of original animation arithmetic parity.

## High Stakes skid marks

The recovered trail and storage code is in `src/Race/NFS4/SkidMarks.h`;
`WheelEffects.h` recovers wheel effects and mark appearance;
`WheelMarkTrail.h` handles contact/material transitions.
High Stakes samples these rules from the completed physics tick in
`SkidMarkSystem::UpdateNFS4`, independently of whether audio is enabled. Its
renderer draws persistent quads with the installed game's textures. The old
procedural, time-fading path remains for legacy physics. NFS3 shares the
HS trail geometry/storage while retaining its own emission and strength rules.

## Original behavior recovered

Evidence comes from the installed High Stakes executable with SHA-256
`17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980`.
Game binaries, extracted textures and decompiler output remain build-local.

| Routine | Behavior |
| --- | --- |
| `00539950` | Break the wheel trail and clear its pending first edge. |
| `005399b0` | Normalize the movement vector, cross it with the road normal, and form the two edges using the supplied half-width. |
| `00539a70` | Sample once per increasing game tick, accumulate movement until it exceeds 0.25 m, accept lengths up to and including 8 m, break on longer movement. A stopping sample may flush a final quad even on the same tick. |
| `00521b00` | Store quads in a 512-entry circular pool per track block, lifting world Y by 0.075 m and rounding block-relative positions into signed 1/256 m coordinates. Reject starts or ends more than 100 m from the block origin in XZ. |
| `00521e80` | Render each stored quad with its selected texture, start/end vertex alpha, and integer longitudinal texture repeat count. No age or lifetime fade. |
| `00533a80` | Load `skd0`, `skd1`, and `skdg` from `data/gameart/sfx.fsh`. |
| `0044b9f0` | Derive each wheel's effect from axle slip and vehicle slip ratio, gated by road alignment and airborne state; apply recorded network/replay axle flags where enabled. |
| `004497d0` | Derive opacity strength from wheel effect, speed, angular velocity, steering-adjusted velocity alignment and axle wheelspin/lock state. |
| `0044b820` | Select no mark, rubber, or ground from effect strength and the original weather/surface table. |

The first edge has zero opacity. Later opacity is calculated from the supplied
strength through a 16.16 intermediate and clamped to 15..143. UV repeats are
round-to-nearest-even of twice the segment length, clamped to 1..15. Rubber
marks consume one word of the original additive random generator to choose
`skd0` or `skd1`; ground marks always use `skdg` without consuming randomness.
The caller initializes half-width to 0.18 m, but `004497d0` overwrites it via
its EBX output pointer. The actual width blends wheel X extent with 0.4 times
wheel Z extent according to velocity alignment. The ground path multiplies
that result by 2.25. `00508d70` initializes wheel dimensions to
`(0.18, 0.19, 0.19)` before model-part processing. `004ecac0` computes half
of each wheel mesh's axis-aligned extent. Runtime extracts those extents
from the corresponding wheel models, retaining the defaults for absent
parts. Wheel order is front-left, front-right, rear-right, rear-left.

The module accepts strength, contact position, road normal, material and tick
as inputs. This keeps the original visual behavior reusable by NFS3 without
coupling it to either simulation's internal memory layout.

Stored skid quads are bounded per track block. The renderer caches their geometry
and refreshes changed blocks instead of rebuilding every historical mark on
every frame. NFS3 shares the High Stakes ribbon geometry and storage while
retaining its own emission and strength rules; Bullet uses the procedural path.

Vehicle rendering interpolates the two completed simulation poses. Translation
is linear and orientation uses quaternion interpolation. Cameras follow that
same rendered pose. Resets replace both history entries to avoid sweeping across
the track; tyre marks sample completed physical poses before interpolation.

## Tyre and surface particles

LibOpenNFS supplies the original particle profiles, surface/weather rules and
`sfx.fsh` images. Day uses `SPxx` sprites and night uses `SNxx`. Missing sprites
disable their emitters. Wheel contacts, slip, speed and weather become generic
`WheelParticleInput` values for both player and AI cars.

Motion advances at 64 Hz; emission and lifetime advance at 32 Hz. The 600-slot
pool reuses the shortest-lived particle when full. Its random stream is separate
from physics and AI. Main and mirror views draw the same state without advancing
it. Billboards are depth-tested without depth writes and use premultiplied alpha.

The NFS3 profiles start at `00560b60` (stride `80h`), and High Stakes profiles at
`005bf310` (stride `90h`). Surface tables are at `00553080` and `005bfe00`.
Smoke thresholds are 5 on NFS3's 0..10 effect scale and 0.5 on High Stakes' 0..1
scale. High Stakes halves front-wheel emission. Both exclude leaves from the
rear-wheelspin speed boost.

Random sequences and billboard projection are engine-owned. Collision sparks,
exhaust flames, particle shadows and track-specific sprite substitutions remain
unimplemented. Bullet does not supply these original wheel-effect inputs.
