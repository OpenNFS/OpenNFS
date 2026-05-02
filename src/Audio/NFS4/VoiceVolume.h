#pragma once

#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    // Original 00566670. The two envelope arguments are the signed high words
    // of the middleware's Q16 controls, normally in 0..127. Bank volume may be
    // negative. The caller advances envelopes/modulation and selects its sample.
    inline std::int8_t EvaluateVoiceVolume(std::int8_t master, std::int16_t volumeEnvelope, std::int8_t bankVolume,
                                          std::int16_t amplitudeEnvelope, std::optional<std::int8_t> modulation = {},
                                          std::span<std::int8_t const> volumeCurve = {}) {
        constexpr int UnityLevel = 127;
        constexpr int VolumeDivisor = UnityLevel * UnityLevel * UnityLevel;
        // The executable multiplies in 32 bits, even for out-of-range envelopes.
        auto product = std::uint32_t(master) * std::uint32_t(volumeEnvelope) * std::uint32_t(bankVolume) *
                       std::uint32_t(amplitudeEnvelope);
        auto narrow = [](int value) { return std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(value)); };
        auto level = narrow(std::bit_cast<std::int32_t>(product) / VolumeDivisor);
        if (modulation)
            level = narrow(int(*modulation) * level / UnityLevel);
        if (!volumeCurve.empty()) {
            // The original indexes with the signed level; malformed data could
            // read before the curve. Reject that case instead of reading memory.
            if (level < 0 || static_cast<std::size_t>(level) >= volumeCurve.size())
                throw std::out_of_range("Voice volume curve index outside its data");
            level = volumeCurve[level];
        }
        return level;
    }
} // namespace OpenNFS::NFS4
