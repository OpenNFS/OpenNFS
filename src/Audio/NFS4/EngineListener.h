#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>

namespace OpenNFS::NFS4 {
    struct EngineListenerControls {
        int masterVolume{}, tableBlend{};
        std::uint16_t curveIndex{}, rateMultiplier{}, distanceGain{};
        std::int16_t pan{};
        std::uint8_t slotGroupBlend{};
    };

    // Original 0042f190. Inputs are original fixed-point controls; converting
    // world-space listener/car state remains the caller's responsibility.
    inline EngineListenerControls PrepareEngineListener(int masterVolume, int curveIndex, int throttleBlend, int distanceControl,
                                                        int rateControl, int panControl, int directionControl, bool splitScreen,
                                                        int playerIndex) {
        EngineListenerControls result;
        result.masterVolume = masterVolume;
        result.curveIndex = static_cast<std::uint16_t>(curveIndex);
        result.rateMultiplier = static_cast<std::uint16_t>(rateControl >> 4);
        auto const blended = std::bit_cast<std::int32_t>(std::uint32_t(throttleBlend) + std::uint32_t(throttleBlend >> 5));
        result.tableBlend = blended < 4 ? 0 : std::min(blended, 127);
        if (splitScreen)
            panControl = playerIndex == 0 ? 0x3fff : 0xc000;
        constexpr int FullDistanceGain = 0x3fff;
        if (distanceControl == 0) {
            result.slotGroupBlend = 30;
            if (!splitScreen)
                panControl = 0;
            result.distanceGain = FullDistanceGain;
        } else {
            auto const group = static_cast<std::uint8_t>((directionControl >> (directionControl < 0 ? 11 : 10)) + 44);
            result.slotGroupBlend = std::min<unsigned>(group, 127);
            auto const gain = std::bit_cast<std::int32_t>(std::uint32_t(FullDistanceGain) - std::uint32_t(distanceControl) * 512);
            result.distanceGain = gain < 0 ? 0 : static_cast<std::uint16_t>(gain);
        }
        result.pan = std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(panControl));
        return result;
    }
} // namespace OpenNFS::NFS4
