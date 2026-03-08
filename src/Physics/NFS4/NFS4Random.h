#pragma once
#include <cstdint>

namespace OpenNFS::NFS4 {
    // Original Watcom rand(), 0x0054cfec. The game shares this stream between
    // consumers; keep it in session state rather than reseeding per vehicle.
    struct OriginalRandom {
        std::uint32_t state{1};
        [[nodiscard]] std::uint32_t Next() {
            constexpr std::uint32_t kMultiplier = 0x41c64e6d;
            constexpr std::uint32_t kIncrement = 12345;
            state = state * kMultiplier + kIncrement;
            return (state >> 16) & 0x7fff;
        }
    };
}
