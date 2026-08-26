#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    // 00411965..004119bf. driverInputType is settings +0x1c; preserve the
    // original selector until its input-device enum has been recovered.
    inline int EngineRpmControl(int rpm, int redlineRpm, int driverInputType, std::uint16_t airborneTicks) {
        constexpr int standardHeadroomRpm = 2000;
        constexpr int typeOneHeadroomRpm = 1000;
        constexpr int airborneHeadroomReductionRpm = 500;
        constexpr unsigned airborneThresholdTicks = 5;
        int const headroom = driverInputType == 1 ? typeOneHeadroomRpm : standardHeadroomRpm;
        int const denominator = redlineRpm + headroom - (airborneTicks > airborneThresholdTicks ? airborneHeadroomReductionRpm : 0);
        if (denominator <= 0) throw std::invalid_argument("Invalid engine audio redline");
        auto const numerator = std::bit_cast<std::int32_t>(std::uint32_t(rpm) * 127u);
        return numerator / denominator;
    }

    // 00417488..004174b5. The caller supplies a 16.16 rate multiplier;
    // use the original 32-bit product and signed truncation before clamping.
    inline int EnginePitchControl(int rpmControl, std::int32_t rateMultiplier) {
        auto const product = std::bit_cast<std::int32_t>(std::uint32_t(rpmControl) * std::uint32_t(rateMultiplier));
        return std::clamp(product / 65536, 0, 100);
    }
}
