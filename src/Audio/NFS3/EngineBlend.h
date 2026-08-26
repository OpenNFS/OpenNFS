#pragma once
#include <array>
#include <cstdint>

namespace OpenNFS::NFS3 {
    // NFS3 PC 0041772a..0041779d, curve at 00552a38: crossfade between engine
    // bank slots 0 and 1, before distance attenuation and effects volume.
    // The source is the throttle byte at car offset 0x508, also used by the powertrain.
    inline constexpr std::array<std::uint8_t, 129> EngineBlendCurve{
        0, 3, 7, 10, 13, 16, 19, 22, 24, 27, 29, 31, 33, 35, 37, 39,
        41, 43, 45, 46, 48, 50, 51, 53, 54, 55, 57, 58, 60, 61, 62, 63,
        65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80,
        81, 82, 83, 84, 84, 85, 86, 87, 88, 88, 89, 90, 91, 91, 92, 93,
        94, 94, 95, 96, 96, 97, 98, 98, 99, 100, 100, 101, 101, 102, 103, 103,
        104, 104, 105, 106, 106, 107, 107, 108, 108, 109, 109, 110, 110, 111, 111, 112,
        112, 113, 113, 114, 114, 115, 115, 116, 116, 117, 117, 118, 118, 119, 119, 119,
        120, 120, 121, 121, 122, 122, 122, 123, 123, 124, 124, 125, 125, 125, 126, 127,
        127
    };

    struct EngineBlend {
        std::uint8_t control{};
        std::uint8_t slot0{}, slot1{};
    };

    inline EngineBlend AdvanceEngineBlend(std::uint8_t previous, std::uint8_t input) {
        // Integer division truncates toward zero, including the decay branch.
        constexpr int riseDivisor = 2;
        constexpr int decayDivisor = 8;
        int const delta = int(input) - int(previous);
        auto const control = static_cast<std::uint8_t>(int(previous) + delta / (delta < 0 ? decayDivisor : riseDivisor));
        unsigned const index = control / 2;
        return {control, EngineBlendCurve[index], EngineBlendCurve[128 - index]};
    }
}
