#pragma once

#include <cmath>
#include <limits>

namespace OpenNFS::ClassicPhysics {
    // x87 FMUL with a binary64 memory operand and PC=24 rounds the exact
    // product directly to 24 significant bits. double(a*b) followed by a float
    // cast can round twice at a binary32 midpoint. Recover the product residual
    // with an explicit double FMA to resolve that rare tie, including on MSVC
    // where long double has only binary64 precision.
    inline float MultiplyOriginalConstant(float value, double constant) {
        double const product = static_cast<double>(value) * constant;
        float const rounded = static_cast<float>(product);
        if (!std::isfinite(rounded) || product == static_cast<double>(rounded)) return rounded;
        float const adjacent = std::nextafter(rounded, product > rounded ?
                                              std::numeric_limits<float>::infinity() : -std::numeric_limits<float>::infinity());
        double const midpoint = (static_cast<double>(rounded) + static_cast<double>(adjacent)) * 0.5;
        if (product != midpoint) return rounded;
        double const residual = std::fma(static_cast<double>(value), constant, -product);
        if ((product > rounded && residual > 0) || (product < rounded && residual < 0)) return adjacent;
        return rounded;
    }
}
