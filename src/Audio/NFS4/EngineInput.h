#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    // Original 0042d918..0042d9f0. alternateScale is selected by the original
    // per-driver field at 007c4d84 + driver*112; its gameplay meaning is unresolved.
    inline int EngineCurveIndex(int rpm, int idleRPM, int redlineRPM, bool alternateScale) {
        constexpr int CurveSamples = 512;
        constexpr int NormalScale = 115;
        constexpr int AlternateScale = 130;
        if (idleRPM < 0 || redlineRPM <= 0 || redlineRPM > 1000000)
            throw std::out_of_range("Invalid engine audio RPM calibration");
        auto const delta = std::uint32_t(rpm) - std::uint32_t(idleRPM >> 1);
        auto const numerator = std::bit_cast<std::int32_t>(delta * CurveSamples * (alternateScale ? AlternateScale : NormalScale));
        int const denominator = ((redlineRPM >> 1) + redlineRPM) * 100;
        return std::clamp(numerator / denominator, 0, CurveSamples - 1);
    }

    // Original 0042d812..0042d875 smooths the throttle byte before 0042f190
    // applies the load-table blend. Falling throttle decays more slowly.
    inline int SmoothEngineThrottle(int current, std::uint8_t requested) {
        return current + (int(requested) - current) / (requested < current ? 8 : 2);
    }
} // namespace OpenNFS::NFS4
