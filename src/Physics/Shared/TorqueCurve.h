#pragma once

#include <algorithm>
#include <span>

namespace OpenNFS::Physics {
    // NFS3 0x004a8a99 and NFS4 0x004fdac0 use this expression ordering.
    // Callers supply a nonempty curve and their game's sample coordinate.
    // Compile with strict floating-point arithmetic: replacing this with lerp
    // or contracting multiply/add changes original binary32 results.
    inline float SampleTorqueCurve(std::span<float const> curve, float coordinate) {
        coordinate = std::clamp(coordinate, 0.0f, static_cast<float>(curve.size() - 1));
        auto const index = static_cast<std::size_t>(coordinate);
        if (coordinate == static_cast<float>(index)) return curve[index];
        float const slope = curve[index + 1] - curve[index];
        float const intercept = curve[index] - static_cast<float>(index) * slope;
        return slope * coordinate + intercept;
    }
}
