#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OpenNFS {
    // Voodoo2 THRASH driver 60001590/600015d0. Four reciprocal-depth
    // intervals per exponent; these are not uniformly spaced world distances.
    struct GlideFog {
        static constexpr unsigned TableSize = 64;
        using Table = std::array<std::uint8_t, TableSize>;

        static float Depth(unsigned index) {
            return std::ldexp(1.f, 3 + static_cast<int>(index / 4)) / float(8 - index % 4);
        }

        static Table Generate(float density) {
            float const normalization = 1.f / (1.f - std::exp(-Depth(TableSize - 1) * density));
            Table table;
            for (unsigned i = 0; i < TableSize; ++i) {
                float const amount = (1.f - std::exp(-Depth(i) * density)) * normalization;
                table[i] = static_cast<std::uint8_t>(std::nearbyint(std::clamp(amount, 0.f, 1.f) * 255.f));
            }
            return table;
        }
    };
}
