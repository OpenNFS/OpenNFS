# NFS2 and PlayStation vehicle interoperability

Track and car dimensions are converted in LibOpenNFS before creating engine assets.
NFS2 PC/SE and NFS2/NFS3 PS1 TRK/COL positions use signed 16.16 coordinates;
local TRK vertices are multiplied by 256 before that conversion. GEO local
vertices use signed 8.8 coordinates and part origins use 16.16. `NFS2/Units.h`
names those conversions instead of approximating them with 0.00001 and 0.004.
Scenery animation positions use the same scale as static scenery. The track
inspection tool exports these same metre units. Existing PC NFS3/NFS4 art scales
are unchanged.

GEO vehicle parts are combined into a body and four complete wheel assemblies.
The body bounds define the common origin; wheel vertices are centered around
individual wheel bounds and their positions remain relative to the body. This
keeps the collision box, wheel contacts, AI obstacle rays and renderer in the
same coordinate system. Wheel discs and tyres move together. Lower-detail
models are decoded but not overlaid on the high-detail car.

NFS3 PS1 GEO has 32 parts. Each part stores vertices, RGB material colours,
normals and polygons, in that order. Each of the first three tables is padded
to an even number of complete records. Polygon fields after the vertex indices
are colour indices and normal indices, not normal indices and UV indices.
The loader validates vertex indices and rejects incomplete vehicles from the
selector rather than constructing missing wheels.

Car textures are decoded directly into generic texture assets, with named
polygon texture layers and half-texel UV bounds. PSH header +12 bit 0x4000
means the image was packed with a quarter turn. NFS3 PS1 PAL code at 800c48d0
constructs the corresponding GPU UV order; the car loader undoes that packing
before uploading. PC GEO vertical UV ordering follows the face mapping bit;
compare the [NFS2 format research](https://github.com/AndyGura/nfs-resources-converter/blob/main/resources/NFS2.md).

NFS2's green texture ramp becomes neutral shading with a primary-paint material
selector. PS1 quantization can leave small equal red/blue components in that
ramp. NFS3 PS1 additionally assigns primary (green) and secondary (blue) paint
through its GEO colour table, independently of the grayscale texture. Material
variants preserve those assignments, transparencies and original pixel detail.
The selector currently offers a common six-colour palette; these are not claimed
to reproduce every original game's showroom colour names or RGB choices.
Missing NFS2 PS1 bitmap references use a neutral paint material. Original lamp
texture switching and all special face flags are not reconstructed here.

NFS2 SE keeps GEO models and performance records in `gamedata/sim/cardata/cardata.viv`.
The loader reads these in memory, uses case-insensitive entry names, and caches
the archive per thread until its modification time changes. It does not write
into the game installation. Loose GEO and performance files take precedence.

Cross-version combinations use the existing Bullet compatibility fallback.
NFS2 and PS1 DAT/QDA performance records feed the generic drivetrain. NFS3 PS1's
368-byte record shares the 356-byte NFS2 prefix and appends three values that
are currently unused. Torque curves, gearing, mass and braking are imported;
this is not an emulation of either PS1 game's original physics. The adapter
retains Bullet's existing friction baseline and permits a 0.5-radian road-wheel
angle, rather than interpreting the original grip multiplier as Bullet friction.
Cars without a supported performance record retain the generic fallback.

## Materials

PS1 paint/detail palette edges do not always have identical red and blue
channels. Texture paint classification uses the same dominant-green rule
as GEO face materials; the Isdera's mixed edge colours are included, while
transparent texels retain their alpha.

NFS2 SE track colour keys include both (0,248,0) and (0,251,0) in Monolithic
Studios. The loader removes the near-maximum pure-green key range before GPU
upload, clearing RGB as well as alpha to prevent green mip/filter fringes.
Ordinary darker foliage and colours with nonzero red/blue are preserved.

NFS3 PS1 models such as zbons have closed, textured body panels across the
wheel wells. Their rim meshes sit slightly behind those panels. This remains
visible with backface culling enabled. LibOpenNFS supplies a generic 0.08 m
wheel depth allowance, consumed by the car renderer without altering mesh
positions, lighting positions or physics. This is a presentation adaptation
for depth-buffered rendering, not a recovered original file field or an exact
reproduction of the PS1 drawing order. Other vehicle loaders leave it at zero.

## NFS2 PlayStation track corrections

NFS2 PS1 uses the NFS2 PC-layout TRK/COL geometry (six-byte vertices and
eight-byte polygons), with PSH textures and a different HRZ horizon layout.
It must not use NFS3 PS1's vertex/polygon sizes. All format handling stays in
LibOpenNFS; OpenNFS consumes the resulting geometry, names, sky and animations.

## Geometry

All seven installed tracks have the same six polygon-count words found in the
NFS3 PS1 audit: two groups each for low, medium and high detail. The former
parser selected an incomplete slice as high detail and skipped the remaining
polygon records. The corrected count pairs account for the complete mesh up
to the extra-block table, with only 0–2 bytes of alignment. Every vertex index
in all six groups is valid. This layout also matches NFS2 PC/SE; the shared
parser handles it consistently.

| File | Installed name | Full-detail polygons |
| --- | --- | ---: |
| ztr00 | Proving Grounds | 17,709 |
| ztr02 | Outback | 19,571 |
| ztr03 | North Country | 25,038 |
| ztr05 | Pacific Spirit | 24,376 |
| ztr06 | Mediterraneo | 20,492 |
| ztr07 | Mystic Peaks | 23,005 |
| ztr08 | Monolithic Studios | 22,515 |

These counts exclude separate scenery structures. The two groups within each
LOD are retained without assigning an unverified rendering meaning to them.

## Textures and horizons

PSH image rows are aligned to **16-bit words**. Four-bit images therefore round
their stored width to four pixels; eight-bit images round to two pixels. The
old tight-row reader shifted each subsequent row on affected images, producing
diagonal buildings, trees and sky bands. The reader and colour converters now
agree on the padded stride. Low-nibble-first ordering, local palettes and PS1
transparency continue to use the existing shared decoder. NFS3 PS1's affected
textures benefit from this correction too.

For example, Mediterraneo texture 0010 is 54×109 at four bits per pixel. Its
pixel payload is 28×109 bytes, not 27×109. North Country's 85-pixel horizon
panels similarly use 44 bytes per row, not 43. Attachment offsets independently
confirm these extents, including alignment after the complete image.

NFS2 PS1 horizons were never loaded. Their 24 numeric HRZ values specify mirror,
radius, rotation, projection distance, base height, gradient height/midpoint,
image top/bottom, and five RGB colours. They feed the shared sky renderer.
The first eight PSH images supply the panorama. Cropped panels align at their
bottom edges; differing widths are resampled into equal-angle sectors. This
is necessary for Proving Grounds' 50/54/64-pixel panels. Mirrored panoramas
retain the reflected half.

## Names and scenery

The installed English names come from `ztext.eng`, records 28–34. Records are
12 bytes with a little-endian string offset at byte +8. Proving Grounds starts
at file offset 13,138. The physical IDs follow NFS2's track order
`00,02,03,05,06,07,08`. `Shared::LoadTrackNames` supplies these names to the
existing catalog; no geometry load is needed to label the selector.

Global scenery is instantiated by placement references, rather than by
mesh index. Proving Grounds has two animated references to mesh 0 and an
unreferenced mesh 1. Previously only the first animation was used, while mesh 1
was invented at the origin. Both authored animated placements exist and
unused meshes remain unused. Reference blocks 7, 18 and 19 are considered.
Existing decoded animations remain independent of render rate.

## NFS2 and PlayStation track objects

LibOpenNFS decodes XBID 11 into 20-byte TrackObject records. Type-4 structure
placements in XBID 7/18/19 retain their final 32-bit local object index. This
index, rather than coincident coordinates or the global object ID, joins a
visible mesh placement to its collision metadata. PS1 collision centres often
differ from the placement origin; the mesh stays at its authored placement.

The importer emits every placement, including multiple uses of one mesh, with
distinct entity IDs. Linked objects become generic collidable TrackEntities;
type 2 is dynamic, type 1 solid. NFS3 PS1 type 3 is conservatively solid pending
confirmation of its additional original behaviour. Unreferenced XBID 11 records
do not create invisible colliders, and invalid links are reported and skipped.
Unreferenced geometry retains the earlier block-origin fallback.

OpenNFS already registers generic collidable entities in Bullet, with static
triangle meshes for fixed props and sleeping convex bodies for dynamic props.
Contacts wake dynamic props and their visible meshes follow the resulting pose.
Reloading the race reconstructs the authored state. No duplicate collision-only
render entity is created, and no NFS-format logic was added to the engine.

This is functional collision/knockable-prop support, not the original games'
complete object simulation. The original radius, height, ID and remaining bytes
are retained in the raw record. Collision currently uses the visible mesh and
the shared prop mass/response, rather than the original circular collision test,
knock-over speed threshold or object state table.

## TR02B investigation

The installed PAL TR02B is absent from the original menu's track-ID table. It
shares Empire City's opening scenery, but is not simply another name for TR02A:
it has 189 blocks versus 154, and 1,511 road rows versus 1,230. Its catalogue has
396 texture mappings versus 809. OpenNFS continues to label it an alternate;
the files inspected do not establish an official name or a completed design.

## Recovered geometry

The PS1 track-block header has six 16-bit polygon counts at offsets 76–87.
They form **two groups per LOD**, ordered low, medium, high. The old common
parser treated the first three words as low/medium/high and the last three as
padding. It therefore selected the wrong portion of the polygon table and
never read its end. This was a parser error, not evidence of unfinished art.

The NFS3 PS1 parser sums each pair into the shared loader's LOD totals.
NFS2 PC/SE/PS1 uses the same paired counts. The purpose of the two groups within
each level is unconfirmed; they do not select separate materials or blending
modes in OpenNFS.

For TR02B:

| Geometry | Polygons |
| --- | ---: |
| Low detail | 4,080 |
| Medium detail | 7,390 |
| Full detail | 14,296 |
| Previously selected, incorrect slice | 7,375 |

All 15 installed PS1 tracks satisfy the corrected extents and have valid vertex
indices across all six groups. Before this correction, TR02B had 86,670 bytes
outside the parser's declared extents. The polygon groups account for 85,866
of these. A 378-byte block-to-superblock lookup table accounts for the remaining
nonzero bytes; the remaining 426 bytes are zero alignment gaps. The COL file
has no unexplained gaps. This accounts for byte ranges, **not every field's
meaning**.

## Remaining leads

- Extra block 10: 109 records in 64 blocks, 16 bytes each. The payload resembles
  three 32-bit coordinates and a small identifier. Its purpose is unconfirmed.
- Extra block 11 contains collidable object metadata. Its placement link is
  the final word of a type-4 structure reference, as described above.
- The fourth 16-bit component of each PS1 vertex is populated, with values
  consistent with packed colour. It is still ignored; colour channel order,
  intensity and use by the original renderer need verification before applying it.
- There are 536 local structures and 536 references: 498 type 1 and 38 type 4.
  Type 4 links to the local XBID 11 object table through its trailing word.
  There are no type 3 animated references in TR02B and no global structure
  block in its COL file. TR02A does contain global animated structures; that
  is a real asset difference, not a currently hidden TR02B structure list.
- The 9,826,144-byte `.trm` starts with EA `SCHl`, `SCCl`, `SCDl` stream chunks.
  It is audio data, not an extra terrain model.

Nothing in this audit demonstrates a hidden, finished version of the track.
The corrected full-detail geometry is a substantial improvement using authored
data. Unknown placement records, vertex shading and texture metadata are the
next useful research targets rather than inventing scenery to fill gaps.
