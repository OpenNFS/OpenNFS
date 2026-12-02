# Implementation notes

These notes describe the data imported from the original games, the runtime
algorithms that use it, and the places where OpenNFS supplies its own behaviour.

- [Engine ownership and settings](EngineArchitecture.md)
- [NFS3 physics](physics/NFS3.md)
- [High Stakes physics and AI](physics/NFS4.md)
- [Audio](audio.md)
- [NFS2 and PlayStation assets](LegacyAssets.md)
- [Rendering and track effects](Rendering.md)
- [Race presentation](RacePresentation.md)

The native tests cover arithmetic, parsing and state transitions. The probes in
`tools/` also accept installed game assets. Executable comparison scripts under
`tools/nfs3` and `tools/nfs4` require locally supplied game binaries. Passing a
routine-level comparison does not establish whole-game equivalence.
