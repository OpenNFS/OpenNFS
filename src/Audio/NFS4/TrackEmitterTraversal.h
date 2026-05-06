#pragma once

#include <cstdint>
#include <span>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    struct TrackEmitterTraversal {
        bool loopSelected{};
        int stopChannel{-1};
    };

    // 00435180, after the camera supplies its current track block. Unlike the
    // render adapter's shortened neighbour list, -1 is a hole, not a terminator.
    // The callback processes only the FIRST source in each nonempty block and
    // returns the loop-selection result from 00437d00. Duplicate entries remain.
    template <class Visit>
    TrackEmitterTraversal TraverseTrackEmitters(std::span<std::int16_t const> neighbours,
                                                 std::span<std::uint32_t const> sourceCounts,
                                                 bool skippedView, int player, Visit &&visit) {
        TrackEmitterTraversal result;
        if (skippedView) return result;
        if (neighbours.size() != 300) throw std::invalid_argument("Original track neighbour table must have 300 entries");
        for (auto const block : neighbours) {
            if (block == -1) continue;
            if (block < 0 || std::size_t(block) >= sourceCounts.size())
                throw std::out_of_range("Track sound neighbour outside block table");
            if (sourceCounts[block]) result.loopSelected |= visit(static_cast<unsigned>(block), result.loopSelected);
        }
        if (!result.loopSelected) result.stopChannel = player ? 32 : 18;
        return result;
    }
}
