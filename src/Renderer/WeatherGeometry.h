#pragma once

#include "WeatherProjection.h"
#include <algorithm>

namespace OpenNFS::WeatherEffects {
    // Visible-particle geometry from NFS3 004de700 / HS 00544280. Occlusion/respawn decisions
    // precede this stage; the caller owns world-space particle lifetime.
    inline std::array<ProjectedWeatherPoint, 3> RainTriangle(ProjectedWeatherPoint current,
        ParticleHistory &history, WeatherProjection const &view) {
        current.clip = WeatherClip(current.x, current.y, current.reciprocalDepth, view);
        if (!history.projected) {
            history.screenX = current.x;
            history.screenY = current.y;
        }
        auto previous = current;
        previous.x = (current.x + history.screenX) * .5f;
        previous.y = (current.y + history.screenY) * .5f;
        previous.clip = WeatherClip(previous.x, previous.y, previous.reciprocalDepth, view);
        history.screenX = previous.x;
        history.screenY = previous.y;
        history.projected = true;
        auto edge = current;
        constexpr float kRainWidthPixels = 2;
        edge.x += kRainWidthPixels;
        edge.clip = WeatherClip(edge.x, edge.y, edge.reciprocalDepth, view);
        return {previous, current, edge};
    }

    // NFS3 004de070 / HS 00543ba0: a top-left-anchored square, shrinking linearly with depth.
    inline std::array<ProjectedWeatherPoint, 4> SnowQuad(ProjectedWeatherPoint current,
        WeatherProjection const &view) {
        constexpr float kSize = 6.f, kRange = 20.f, kScreenScale = 2.f, kMinimumPixels = 1.f;
        float const depthSize = (current.depth * kSize) * (1.f / kRange);
        float const size = std::max((kSize - depthSize) * kScreenScale, kMinimumPixels);
        std::array<ProjectedWeatherPoint, 4> vertices{current, current, current, current};
        vertices[1].x += size;
        vertices[2].x += size;
        vertices[2].y += size;
        vertices[3].y += size;
        for (auto &vertex : vertices)
            vertex.clip = WeatherClip(vertex.x, vertex.y, vertex.reciprocalDepth, view);
        return vertices;
    }
}
