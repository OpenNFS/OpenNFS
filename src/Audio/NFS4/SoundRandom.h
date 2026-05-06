#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>

namespace OpenNFS::NFS4 {
    // 00579530. A call always consumes a word, including zero/negative ranges.
    // Callers decide whether an optional bank property warrants a call at all.
    template <class Random>
    int RandomSoundOffset(int range, Random &random) {
        constexpr int MaximumRange = 65536;
        constexpr int Centre = 16384;
        constexpr unsigned Mask = 32767;
        range = std::clamp(range, 0, MaximumRange);
        int const centred = int(random.Next() & Mask) - Centre;
        auto const product = std::uint32_t(centred) * std::uint32_t(range);
        return std::bit_cast<std::int32_t>(product) >> 14;
    }
}
