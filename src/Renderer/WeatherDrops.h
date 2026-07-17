#pragma once

#include "WeatherProjection.h"
#include <algorithm>
#include <cmath>

namespace OpenNFS::WeatherEffects {
    struct WeatherDrop {
        float x{}, y{};
        int remainingUpdates{};
        float size{}, phase{};
    };
    struct WeatherDropQuad {
        std::array<ProjectedWeatherPoint, 4> vertices;
        std::uint32_t colour{};
    };
    // 004ddb40: screen-attached splash geometry before render-intensity scaling.
    inline WeatherDropQuad DropQuad(WeatherDrop const &drop, Precipitation type,
                                   WeatherProjection const &view) {
        int const lifetime = type == Precipitation::Snow ? 96 : 16;
        float size = drop.size;
        if (type == Precipitation::Rain) size = (static_cast<float>(drop.remainingUpdates) * size) / lifetime;
        // The original floating trig helpers use this constant, not host pi.
        constexpr double kRadiansPerTurn = 6.283184714;
        float const angle = static_cast<float>(drop.phase * kRadiansPerTurn);
        float const cosine = static_cast<float>(std::cos(static_cast<double>(angle)) * size);
        float const sine = static_cast<float>(std::sin(static_cast<double>(angle)) * size);
        auto vertex = [&](float x, float y) {
            x = x * view.scaleX + view.centreX;
            y = y * view.scaleY + view.centreY;
            return ProjectedWeatherPoint{x, y, .1f, .9f, WeatherClip(x, y, .9f, view)};
        };
        auto const brightness = static_cast<std::uint32_t>(128 * drop.remainingUpdates / lifetime);
        return {{{vertex(drop.x + cosine, drop.y + sine), vertex(drop.x - sine, drop.y + cosine),
                  vertex(drop.x - cosine, drop.y - sine), vertex(drop.x + sine, drop.y - cosine)}},
                brightness * 0x01010101u};
    }
    class WeatherDrops {
      public:
        static constexpr std::size_t Capacity = 20;
        using Pool = std::array<WeatherDrop, Capacity>;
        // 004dd930: allocate the first free screen-attached drop. The transform
        // supplies camera-space coordinates; viewport scaling happens later.
        bool Spawn(std::size_t view, Precipitation type, WeatherPoint point,
                   WeatherProjection const &camera, bool disabled, Random &random) {
            if (disabled || type == Precipitation::None) return false;
            auto &pool = m_pools.at(view);
            auto const free = std::find_if(pool.begin(), pool.end(), [](auto const &drop) { return drop.remainingUpdates == 0; });
            if (free == pool.end()) return false;
            auto transform = [&](unsigned axis, float offset) {
                return ((point.x * camera.basis[axis] + point.y * camera.basis[3 + axis]) +
                        point.z * camera.basis[6 + axis]) + offset;
            };
            float const x = transform(0, camera.translation.x), y = transform(1, camera.translation.y);
            float const depth = transform(2, camera.translation.z);
            float const reciprocal = depth == 0.f ? 65535.f : 1.f / depth;
            constexpr int kRainLifetime = 16, kSnowLifetime = 96;
            constexpr float kRainSize = .2f, kSnowSize = .3f;
            int const lifetime = type == Precipitation::Snow ? kSnowLifetime : kRainLifetime;
            float const maximumSize = type == Precipitation::Snow ? kSnowSize : kRainSize;
            int const variation = std::max(lifetime >> 2, 1);
            free->x = x * reciprocal;
            free->y = y * reciprocal;
            free->remainingUpdates = lifetime - static_cast<int>(random.Next() % variation);
            free->size = std::clamp(random.Unit() * maximumSize, maximumSize * .5f, maximumSize);
            free->phase = random.Unit();
            return true;
        }
        // 004dd5e0 decrements once per accepted particle update, not per frame.
        void Advance(std::size_t view) {
            for (auto &drop : m_pools.at(view)) if (drop.remainingUpdates != 0) --drop.remainingUpdates;
        }
        Pool &Drops(std::size_t view) { return m_pools.at(view); }
        Pool const &Drops(std::size_t view) const { return m_pools.at(view); }
      private:
        std::array<Pool, 2> m_pools{};
    };
}
