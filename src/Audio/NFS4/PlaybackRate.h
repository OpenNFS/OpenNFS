#pragma once

#include <array>
#include <bit>
#include <cstdint>

namespace OpenNFS::NFS4 {
    // Original 005c634c: fractional octave factors, stored without the implicit 256.
    inline constexpr std::array<std::uint8_t, 256> PitchFractionTable{
        0,   1,   2,   2,   3,   4,   4,   5,   6,   7,   7,   8,   9,   9,   10,  11,  12,  12,  13,  14,  14,  15,  16,  17,  17,  18,
        19,  20,  20,  21,  22,  23,  23,  24,  25,  26,  26,  27,  28,  29,  30,  30,  31,  32,  33,  33,  34,  35,  36,  37,  37,  38,
        39,  40,  41,  41,  42,  43,  44,  45,  45,  46,  47,  48,  49,  50,  50,  51,  52,  53,  54,  55,  55,  56,  57,  58,  59,  60,
        61,  61,  62,  63,  64,  65,  66,  67,  67,  68,  69,  70,  71,  72,  73,  74,  75,  75,  76,  77,  78,  79,  80,  81,  82,  83,
        84,  85,  86,  86,  87,  88,  89,  90,  91,  92,  93,  94,  95,  96,  97,  98,  99,  100, 101, 102, 103, 104, 105, 106, 107, 108,
        108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134,
        135, 136, 137, 138, 139, 140, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 154, 155, 156, 157, 158, 159, 160, 161, 163,
        164, 165, 166, 167, 168, 169, 171, 172, 173, 174, 175, 176, 178, 179, 180, 181, 182, 183, 185, 186, 187, 188, 189, 191, 192, 193,
        194, 196, 197, 198, 199, 200, 202, 203, 204, 205, 207, 208, 209, 210, 212, 213, 214, 216, 217, 218, 219, 221, 222, 223, 225, 226,
        227, 229, 230, 231, 232, 234, 235, 236, 238, 239, 240, 242, 243, 245, 246, 247, 249, 250, 251, 253, 254, 255,
    };

    // Original 00567c80. Return a signed Q12 multiplier, preserving x86 wrapping
    // and arithmetic shifts even outside the useful audible pitch range.
    inline std::int32_t CentsToPlaybackRate(std::int32_t cents) {
        constexpr int CentsPerOctave = 1200;
        constexpr std::uint32_t UnityRate = 4096;
        constexpr int FractionIndexScale = 0x369d;
        std::uint32_t rate = UnityRate;
        while (cents >= CentsPerOctave) {
            cents -= CentsPerOctave;
            rate *= 2;
        }
        while (cents <= -CentsPerOctave) {
            cents += CentsPerOctave;
            rate = std::bit_cast<std::uint32_t>(std::bit_cast<std::int32_t>(rate) >> 1);
        }
        int index = (cents * FractionIndexScale) >> 16;
        if (index < -255)
            index = -255;
        bool const negative = index < 0;
        auto const fraction = PitchFractionTable[negative ? index + 256 : index];
        auto const product = rate * (std::uint32_t(fraction) + 256);
        return std::bit_cast<std::int32_t>(product) >> (negative ? 9 : 8);
    }

    struct PlaybackRateState {
        std::uint16_t pitchRate = 0;
        std::uint16_t playbackRate = 0;
    };

    // Original 00567cfc. Values have already passed through any bank-defined
    // pitch/modulation lookup tables. A zero cached pitch rate requests a rebuild.
    inline PlaybackRateState UpdatePlaybackRate(PlaybackRateState state, std::int16_t baseCents, std::int16_t pitchDepth, int pitchValue,
                                                std::int16_t modulationDepth, int modulationValue, bool modulationEnabled,
                                                std::uint16_t rateMultiplier) {
        constexpr int NeutralControl = 64;
        constexpr int ControlFractionBits = 6;
        constexpr int RateFractionBits = 12;
        if (state.pitchRate == 0) {
            int cents = baseCents;
            if (pitchDepth != 0)
                cents += ((pitchValue - NeutralControl) * pitchDepth) >> ControlFractionBits;
            if (modulationEnabled)
                cents += ((modulationValue - NeutralControl) * modulationDepth) >> ControlFractionBits;
            state.pitchRate = static_cast<std::uint16_t>(CentsToPlaybackRate(cents));
        }
        state.playbackRate = static_cast<std::uint16_t>((std::uint32_t(state.pitchRate) * rateMultiplier) >> RateFractionBits);
        return state;
    }
} // namespace OpenNFS::NFS4
