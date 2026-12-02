# Audio

LibOpenNFS decodes EA streams, sound banks and interactive-music maps. The engine
owns selection, voices, buffering and devices. Audio callbacks consume prepared
samples and coherent controls; they do not load assets. Sources and sample
storage outlive the callbacks using them.

## Streams and banks

`EaAudioStream` reads SCHl sections from ASF files or offsets within MUS files
and returns interleaved signed 16-bit PCM. It bounds headers, chunks and decoded
frame counts, and validates rewind. Music decoding runs on a worker with a
bounded PCM queue, rather than loading whole songs into memory.

The shared decoders support the PCM, EA ADPCM and MicroTalk paths needed by the
installed banks. Bank metadata retains sparse slots, variants, loop points,
ordered scalar controls and field-relative control data. The voice pipeline
applies pitch, envelopes, modulation, grouped starts, allocation and release.
Ordering matters: detuning and voice initialization consume random values even
on some failed starts. Slot identity must survive a missing or rejected sample.

The ADPCM work builds on the earlier MusicLoader credited to Valery V.
Anisimovsky and Dmitry Kirnocenskij, with format research by Toni Wilen and
Jesper Juul-Mortensen. The [EA-MUS specification](https://github.com/ValeryAnisimovsky/GameAudioPlayer/blob/master/Specs/EA-MUS.txt)
also documents the interactive-music format. Decoding tests and executable
comparisons live beside the probes; MicroTalk numerical differences and the
host sample interpolation prevent a general claim of mixer equivalence.

## Engines and track sounds

High Stakes retains engine layer tables, RPM/throttle controls, listener
geometry, Doppler, nearby-car priority and grid revving. Static track emitters
use original neighbourhood traversal, quantized positions, clocks and voice
ownership. Rain ambience and impacts use the same bank/voice infrastructure.

NFS3 player engines load `car.bnk`, falling back to `gencar.bnk`, and use slots
0 and 1 with the recovered RPM/pitch and throttle blend. Controls come from race
telemetry for either original physics or Bullet. Opponents use `ocar.bnk` or
`genocar.bnk`. Their current gain falls quadratically from 5 to 75 world units
and pan follows the camera's right vector. This nearby-car spatial rule is an
OpenNFS approximation without Doppler or occlusion.

Skid playback uses `gen.bnk` slot 40, selected by NFS3 routine `00414d70`.
Wheel contact and slip drive the loop; Bullet supplies its own contact/slip
state. Surface-specific rolling, gravel and wet loops remain incomplete.

## Music

Menus cycle installed NFS3 `show1..8.mus` and High Stakes `menu1..4.asf`.
Eligibility and separate music/effects volumes are stored in the general
preferences file. Menu songs play sections in storage order. NFS2 music is not
included. High Stakes race music uses sequential streaming.

NFS3 race music uses the MAP/LIN section graph: big-endian stream offsets,
inclusive branch ranges and an authored initial section. A generic segment
selector chooses the next path and offset at section boundaries. Interactive
buffering is about 250 ms so decisions can follow the race. Terminal or unmatched
sections restart at the initial section.

OpenNFS currently maps absolute player speed from 0..200 km/h to intensity
0..100. Original intensity calculation, special-event records and random
selection are not recovered. The music follows authored dynamic branches,
but the driving conditions that select them are a host policy.
