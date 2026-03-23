#pragma once

#include <cmath>
#include <limits>

namespace OpenNFS::ClassicPhysics {
    // PC=24 limits the x87 significand, but retains its extended exponent.
    // Scale by a power of two before squaring so very small/large finite
    // velocities do not underflow/overflow in binary32 intermediates.
    inline float OriginalPlanarMagnitude(float x, float z) {
        float const maximum = std::fmax(std::abs(x), std::abs(z));
        if (maximum == 0 || !std::isfinite(maximum)) return std::sqrt(x*x+z*z);
        int exponent{};
        std::frexp(maximum, &exponent);
        if (exponent <= 62 && (x == 0 || std::abs(x) >= 0x1p-63f) &&
            (z == 0 || std::abs(z) >= 0x1p-63f)) return std::sqrt(x*x+z*z);
        x = std::ldexp(x, -exponent);
        z = std::ldexp(z, -exponent);
        return std::ldexp(std::sqrt(x*x+z*z), exponent);
    }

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
