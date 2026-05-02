#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <limits>

namespace OpenNFS::NFS4 {
    // Normal racing branch of 00428c40. The grid has its own rev state.
    inline int NearbyEnginePitch(int rpm, int redlineRPM) {
        if (redlineRPM <= 0 || redlineRPM > std::numeric_limits<int>::max() - 2000)
            throw std::invalid_argument("Invalid nearby-engine redline");
        auto const scaled = std::bit_cast<std::int32_t>(std::uint32_t(rpm) * 127u) / (redlineRPM + 2000);
        return std::clamp(std::bit_cast<std::int32_t>(std::uint32_t(scaled) - 10u), 0, 127);
    }
    struct NearbyVoiceControls { int volume{}, pitch{}, speedBlend{}; };
    // Original 0042dbc0, before voice lookup/start/update. soundType retains
    // the game's selector: type 1 has short range and relative-speed gain.
    inline NearbyVoiceControls PrepareNearbyVoice(int soundType, int distanceSquared, int pitchControl,
                                                  int dopplerQ16, int relativeSpeedQ16, bool alternateRange) {
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        auto multiply = [&](int a, int b) { return wrap(std::uint32_t(a) * std::uint32_t(b)); };
        constexpr int NormalRangeSquared = 75 * 75, AlternateRangeSquared = 100 * 100;
        int const range = (alternateRange ? AlternateRangeSquared : NormalRangeSquared) >> (soundType == 1 ? 4 : 0);
        int volume = distanceSquared < range ? multiply(wrap(std::uint32_t(range) - std::uint32_t(distanceSquared)), 127) / range : 0;
        if (soundType != 1)
            volume = std::clamp(multiply(wrap(std::uint32_t(pitchControl) + 40), volume) / 128, 0, 127);
        int const speedMagnitude = relativeSpeedQ16 > 0 ? relativeSpeedQ16 : wrap(0u - std::uint32_t(relativeSpeedQ16));
        int const speedBlend = std::min(speedMagnitude / 65536, 40);
        if (soundType == 1) volume = multiply(volume, speedBlend) / 40;
        return {std::min(volume, 127), multiply(pitchControl, dopplerQ16) / 65536, speedBlend};
    }
} // namespace OpenNFS::NFS4
