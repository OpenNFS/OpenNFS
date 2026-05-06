#pragma once

#include "TrackEmitter.h"
#include "TrackEmitterTraversal.h"
#include "TrackListener.h"

namespace OpenNFS::NFS4 {
    struct StaticTrackEmitter {
        std::array<std::int32_t, 3> positionQ16{};
        std::uint32_t type{};
    };
    struct TrackAmbienceView {
        AudioVector position{}, right{}, forward{};
        int player{}, originalTrack{};
        bool skipped{}, splitScreen{}, suppressed{}, mirrored{};
    };
    struct TrackAmbienceState {
        int intermittentPhase{1}; // Original image value at 005aef44; shared by views.
    };

    // Original 00435180 -> 00437d00 -> 00429420 / 00421c10. Camera block and
    // frame clock are supplied by the host; source arrays are indexed by block.
    // Dispatch runs before the next phase is chosen, preserving shared RNG order
    // even when dispatch itself consumes random values for sample selection.
    template <class Random, class Dispatch>
    TrackEmitterTraversal AdvanceTrackAmbience(std::span<std::int16_t const> neighbours,
                                                std::span<std::uint32_t const> sourceCounts,
                                                std::span<StaticTrackEmitter const> firstEmitters,
                                                TrackAmbienceView const &view, std::uint32_t frame,
                                                TrackAmbienceState &state, Random &random, Dispatch &&dispatch) {
        if (!view.skipped && firstEmitters.size() != sourceCounts.size())
            throw std::invalid_argument("Track emitter tables have different block counts");
        return TraverseTrackEmitters(neighbours, sourceCounts, view.skipped, view.player,
            [&](unsigned block, bool selected) {
                auto const &source = firstEmitters[block];
                auto const geometry = PrepareTrackListener(view.position, view.right, view.forward, source.positionQ16);
                auto const emitter = PrepareTrackEmitter(source.type, geometry.distanceQ16, geometry.lateralQ16,
                                                         geometry.forwardQ16, frame, state.intermittentPhase, selected, view.mirrored);
                if (emitter.play) {
                    auto const voice = PrepareTrackVoice(emitter.channel, emitter.slot, 64, 65536, emitter.volume,
                                                         emitter.pan, view.player, view.splitScreen, view.suppressed,
                                                         view.originalTrack, random);
                    if (voice.play) dispatch(voice);
                    if (emitter.randomizePhase) state.intermittentPhase = int(random.Next() & 7u);
                }
                return emitter.loopSelected;
            });
    }
}
