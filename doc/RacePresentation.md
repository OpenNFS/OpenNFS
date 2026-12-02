# Race presentation

The track version selects the start/finish presentation; the HUD theme and
physics model are independent choices. Camera playback and countdown use the
race clock and pause with the race. A 48-tick blend hands the intro camera to
the selected driving view. Missing clips fall back to the driving camera.

## NFS3 camera slots

Loader `0040f280` loads `<track>00a.can` into slot 0, followed by
`<track>01.can` through `<track>06.can` into slots 1–6. It stops at the
first missing file. The separate `<track>00.can` is not used by this loader.

Camera-mode 16 initialization at `00423439..0042349d` chooses:

| Condition, in priority order | Slot | File suffix |
| --- | --- | --- |
| Player flags at `0055eb2e` contain `0x20` | 4 | `04.can` |
| Race mode `006fd3b8` is 0, session mode `006fd3b0` is not 4, and reverse `006fd4c0` is 0 | 0 | `00a.can` |
| Reverse is nonzero | 5 | `05.can` |
| Otherwise | 4 | `04.can` |

No random state, track number, weather, night, or transmission participates in
this branch. Slots 4/5 use the car-relative transform branch in `004253d0`.
Slots 1/6 are selected by `00426680` for the finished-racer camera state;
slots 2/3 are selected by the roadside impact path in `0041d350`. Shuffling
every CAN file would therefore select unrelated event animations.

Forward single races select slot zero. Other event cameras are not random intro
variants. CAN sampling follows the original timing and quaternion arithmetic;
the smooth handoff to the driving camera is an OpenNFS presentation choice.

## High Stakes start and grid

Traced in `nfshs.exe`, SHA-256
`17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980`.

- `0041e760` loads CAN slot zero from `tr00a.can`, then slots 1–6 from
  `tr01.can` through `tr06.can`. It scales position components by `1 / 1.3`
  on load. LibOpenNFS applies that conversion and uses `tr00a.can`.
- `0041ec50` samples the CAN at 64 Hz, defaults invalid frame intervals to six
  ticks, and interpolates quaternion components without normalizing them.
  Its output matches the existing NFS3 sampler byte-for-byte.
- `0043cba0` initializes camera mode 17 with slot zero. Mode 16 instead selects
  the attached forward/reverse slots 4/5. OpenNFS currently uses the authored
  slot-zero intro for its forward single races; this is not random selection
  among event cameras. Other original race/session camera-mode choices are
  not implemented.
- `0051b890` sets the normal race start to tick 512. `0051bbe0` plays sound
  slots 0, 1, 2 and 3 at ticks 320, 384, 448 and 512. These match the existing
  NFS3 single-race presentation clock, which is shared here.
- `004d09b0` draws four 48-pixel lamps at `(224,144)` on the 640×480 canvas,
  with three red lenses and one green lens. `004d0d20` mirrors the two
  half-lamp layers from the `4444` HUD atlas. `004d0c10` adds a 72-pixel glow
  at `(-12,-8)` relative to the active lamp. `00533a80` identifies that glow
  as `glw3` in `sfx.fsh`. The loader supplies this artwork and layout, and the
  renderer preserves additive glow blending. OpenNFS centres and uniformly
  scales the original canvas on widescreen displays.

The smooth 48-tick transition to the selected driving view remains an OpenNFS
presentation choice. Missing intro files fall back to the driving camera.
Countdown audio uses the installed English `cnteng.bnk`, matching the existing
NFS3 language choice.

## Grid placement

Grid placement is **not an exact reproduction of either original game**.
`StartingGrid.h` builds a one- or two-column field behind road row zero,
using vehicle dimensions and available road width. Original pole selection,
per-track offsets, and race-mode-specific placement still need recovery.

High Stakes road response is disabled before GO. `Car::SetPositionOnRoad`
therefore resolves initial hull penetration using its original road-clearance
query, as already done for NFS3. This prevents cars appearing sunken during CAN
playback and jumping upward when the race starts; it does not change grid spacing.

## Driving views, HUD and finish

The view cycle includes cockpit, near/far chase and mouse orbit. Chase yaw lags
the car to keep some body rotation visible while turning. The near/far distances
and view interpolation are host presentation settings.

The NFS3 and High Stakes HUDs use decoded PC artwork and layouts. The opponent
panel reads standings separately from AI vehicle order. Gap times come from
recorded crossings of common road positions and remain blank until enough
history exists. Recovery invalidates crossing history.

Tab cycles the NFS3-style map between local, whole-track corner, whole-track
centre and hidden views. Keypad +/- changes zoom. The legacy mesh map remains
selectable in settings. This map uses the generic virtual road; it is not the
original rasterizer.

At the final-lap finish, the session applies the player's brakes and plays the
track's finish camera before showing results in the menu. Results retain the
leaderboard, completed laps, best laps and total times. Esc pauses simulation,
camera timing and race audio, with continue, restart and quit actions.

## Rotating track previews

Track Selection uses the original low-poly front-end meshes when available:
NFS3 `fedata/art/track/trkgo.viv` contains `go00.fce` through `go08.fce` and
individual TGA textures; High Stakes `data/feart/track/trkgo.viv` contains named
FCE meshes for 19 tracks and a shared `tr.tga`. Existing LibOpenNFS FCE and VIV
readers decode these assets. The renderer preserves part offsets and triangle
UVs, centers and uniformly fits the model, and rotates it into a 512x512 RGBA
target. The existing scene photograph remains in the modern menu; the route
inset displays the model. The classic menu gets a model inset over its preview.
Tracks without these models use a rotating route ribbon built from the
normalized virtual road, including its elevation. Missing scene photographs are
captured from the loaded track geometry and sky. This covers NFS2, NFS2 SE,
NFS2 PS1 and NFS3 PS1 without adding format decoding to the menu. These route
ribbons are generated previews, not recovered original front-end models.

The scene cache lives across menu visits and retains at most twelve tracks.
It releases full track geometry after capture; only images and route points stay
cached. NFS2 PC/SE display names are decoded from the installed English text
entry tables in LibOpenNFS, as with the existing PS1 name support. Unknown/custom
IDs still display their identifier.

Only the selected model and render target remain in GPU memory. Its source files
are extracted to the existing build-local asset cache convention, under
`assets/menu-models/<game>`. Track switches and leaving selection release GPU
resources. The inset's texture survives menu layout resizing through UIManager's
existing image-state preservation.
