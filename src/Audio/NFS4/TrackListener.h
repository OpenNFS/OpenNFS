#pragma once

#include "ListenerGeometry.h"
#include <algorithm>
#include <bit>

namespace OpenNFS::NFS4 {
    struct TrackListenerControls {
        int distanceQ16{}, lateralQ16{}, forwardQ16{};
    };

    // Original 00429420. Track emitters retain their raw FRD Q16 positions.
    // Distance uses max + min/4, first in XZ and then against Y; projections
    // use the float displacement and are normalized by that approximate distance.
    inline TrackListenerControls PrepareTrackListener(AudioVector const &listener, AudioVector const &right,
                                                       AudioVector const &forward, std::array<std::int32_t, 3> const &sourceQ16) {
        constexpr float FixedScale = 65536.f, InverseFixedScale = 1.f / FixedScale;
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        std::array<int, 3> magnitude;
        AudioVector displacement;
        for (unsigned axis = 0; axis < 3; ++axis) {
            auto const delta = wrap(std::uint32_t(sourceQ16[axis]) - std::uint32_t(AudioRound(listener[axis] * FixedScale)));
            magnitude[axis] = delta > 0 ? delta : wrap(0u - std::uint32_t(delta));
            displacement[axis] = float(sourceQ16[axis]) * InverseFixedScale - listener[axis];
        }
        auto approximate = [&](int a, int b) {
            return wrap(std::uint32_t(std::max(a, b)) + std::uint32_t(std::min(a, b) >> 2));
        };
        int const distance = approximate(approximate(magnitude[0], magnitude[2]), magnitude[1]);
        auto project = [&](AudioVector const &axis) {
            if (!distance) return 0;
            int const projection = AudioRound(AudioDot(displacement, axis) * FixedScale);
            if (projection == std::numeric_limits<int>::min() && distance == -1)
                throw std::overflow_error("Original track listener division would overflow");
            auto const normalized = std::int64_t(projection) * 65536 / distance;
            return std::clamp(wrap(static_cast<std::uint32_t>(normalized)), -65536, 65536);
        };
        return {distance, project(right), project(forward)};
    }
}
