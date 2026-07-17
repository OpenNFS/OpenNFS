#pragma once

#include <array>
#include <bit>
#include <cstdint>

namespace OpenNFS::WeatherEffects {
    // Original arithmetic wraps before signed division, including long races.
    inline std::int32_t WeatherAdd(std::int32_t a, std::int32_t b) {
        return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
    }
    inline std::int32_t WeatherSubtract(std::int32_t a, std::int32_t b) {
        return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b));
    }
    inline std::int32_t WeatherMultiply(std::int32_t a, std::int32_t b) {
        return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b));
    }

    class WeatherCycle {
      public:
        // NFS3 00478340 and HS 004c9c30 accumulate durations into endpoints.
        WeatherCycle(std::array<std::int32_t, 4> durations, std::int32_t startTick = 0)
            : m_endpoints(durations), m_startTick(startTick) {
            for (unsigned i = 1; i < m_endpoints.size(); ++i)
                m_endpoints[i] = WeatherAdd(m_endpoints[i], m_endpoints[i - 1]);
        }
        // NFS3 004dd330 / HS 00542c90: reset at the observed cycle boundary, not modulo elapsed time.
        std::int32_t Density(std::int32_t maximum, std::int32_t tick) {
            auto const elapsed = WeatherSubtract(tick, m_startTick);
            auto const [onEnd, fadeOutEnd, offEnd, fadeInEnd] = m_endpoints;
            if (!onEnd || !fadeOutEnd || !offEnd || !fadeInEnd || elapsed < onEnd) return maximum;
            if (elapsed < fadeOutEnd)
                return WeatherMultiply(WeatherSubtract(fadeOutEnd, elapsed), maximum) / WeatherSubtract(fadeOutEnd, onEnd);
            if (elapsed < offEnd) return 0;
            if (elapsed < fadeInEnd)
                return WeatherSubtract(maximum, WeatherMultiply(WeatherSubtract(fadeInEnd, elapsed), maximum) /
                                                WeatherSubtract(fadeInEnd, offEnd));
            m_startTick = tick;
            return maximum;
        }
        std::int32_t StartTick() const { return m_startTick; }
      private:
        std::array<std::int32_t, 4> m_endpoints;
        std::int32_t m_startTick;
    };

    // NFS3 004dd3d0 / HS 00542d90: inclusive road-slice interval, optionally crossing the lap seam.
    inline int WeatherSectionDensity(int maximum, int slice, int start, int end, int fade, int offset, int roadSlices) {
        start += offset;
        end += offset;
        int const fadeInEnd = start + fade;
        int fadeOutStart = end - fade;
        if (start == end && fade == 0) return maximum;
        if (end < start) {
            if (slice < end) slice += roadSlices;
            fadeOutStart += roadSlices;
            end += roadSlices;
        }
        if (slice < start || slice > end) return 0;
        if (fade != 0 && (slice <= fadeInEnd || slice >= fadeOutStart)) {
            if (slice < fadeInEnd) return maximum - maximum * (fadeInEnd - slice) / fade;
            if (slice > fadeOutStart) return maximum - maximum * (slice - fadeOutStart) / fade;
        }
        return maximum;
    }
}
