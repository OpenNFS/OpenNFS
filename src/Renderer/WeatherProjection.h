#pragma once

#include "WeatherParticles.h"
#include <bit>

namespace OpenNFS::WeatherEffects {
    struct WeatherProjection {
        std::array<float, 9> basis{};
        WeatherPoint translation{};
        float scaleX{}, scaleY{}, centreX{}, centreY{};
        float maximumReciprocalDepth{}, left{}, right{}, top{}, bottom{};
    };
    struct ProjectedWeatherPoint {
        float x{}, y{}, depth{}, reciprocalDepth{};
        std::uint8_t clip{};
    };
    // The original compares positive-float bit patterns, preserving its exact
    // signed-zero and clipping-boundary behavior.
    inline std::uint8_t WeatherClip(float x, float y, float reciprocalDepth, WeatherProjection const &view) {
        auto bits = [](float v) { return std::bit_cast<std::int32_t>(v); };
        if (bits(reciprocalDepth) < 0 || bits(reciprocalDepth) >= bits(view.maximumReciprocalDepth)) return 16;
        std::uint8_t result = 0;
        if (bits(y) < 0 || bits(y) < bits(view.top)) result |= 8;
        else if (bits(y) > bits(view.bottom)) result |= 4;
        if (bits(x) < 0 || bits(x) < bits(view.left)) result |= 1;
        else if (bits(x) > bits(view.right)) result |= 2;
        return result;
    }
    // NFS3 004bf4c0 / HS 00454100, used by both particle draw routines. Keep the original
    // multiplication/addition order before reciprocal and viewport projection.
    inline ProjectedWeatherPoint ProjectWeatherPoint(WeatherPoint point, WeatherProjection const &view) {
        auto transform = [&](unsigned axis, float offset) {
            return ((point.x * view.basis[axis] + point.y * view.basis[3 + axis]) +
                     point.z * view.basis[6 + axis]) + offset;
        };
        float const x = transform(0, view.translation.x);
        float const y = transform(1, view.translation.y);
        float depth = transform(2, view.translation.z);
        // This is an equality with 1.0 in the executable, not a zero guard.
        if (depth == 1.f) depth = 1.f / 65535.f;
        float const reciprocal = 1.f / depth;
        float const screenX = view.centreX + (view.scaleX * reciprocal) * x;
        float const screenY = view.centreY + (view.scaleY * reciprocal) * y;
        return {screenX, screenY, depth, reciprocal, WeatherClip(screenX, screenY, reciprocal, view)};
    }
}
