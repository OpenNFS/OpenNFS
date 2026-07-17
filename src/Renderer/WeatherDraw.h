#pragma once

#include "WeatherGeometry.h"
#include <optional>

namespace OpenNFS::WeatherEffects {
    struct RainDropSound {
        unsigned sample{}, volume{}, pan{};
    };
    struct WeatherParticleDraw {
        std::array<ProjectedWeatherPoint, 4> vertices{};
        unsigned vertexCount{};
        std::optional<RainDropSound> sound;
    };

    // NFS3 004de700/004de070 and HS 00544280/00543ba0. Projection is supplied separately so the same draw
    // rules can be used with either the original camera adapter or a test view.
    template<class DropPool>
    inline WeatherParticleDraw DrawWeatherParticle(Precipitation type, std::size_t view,
        WeatherPoint &position, ParticleHistory &history, ProjectedWeatherPoint projected,
        WeatherPoint cameraPosition, WeatherProjection const &camera, DropPool &drops,
        bool dropsDisabled, bool splitScreen, Random &random) {
        WeatherParticleDraw result;
        if (type == Precipitation::None || history.sheltered) return result;
        bool const rain = type == Precipitation::Rain;
        float const range = rain ? 25.f : 20.f;
        auto respawn = [&] {
            position.y = cameraPosition.y + (rain ? 15.f : 20.f);
            position.x = (random.Unit() * range * 2.f - range) + cameraPosition.x;
            position.z = (random.Unit() * range * 2.f - range) + cameraPosition.z;
            if (rain) history.projected = false;
        };
        constexpr float kNearDropDepth = 3.f;
        if (projected.depth > -kNearDropDepth && projected.depth < 0.f) {
            respawn();
            return result;
        }
        if (projected.depth <= 0.f || projected.depth > range || projected.clip) {
            if (rain) history.projected = false;
            return result;
        }
        if (projected.depth < kNearDropDepth && drops.Spawn(view, type, position, camera, dropsDisabled, random)) {
            if (rain) {
                // 00414f90 chooses an impact sample and volume before respawn.
                // Its random calls matter even when no audio device is active.
                RainDropSound sound;
                sound.sample = random.Next() & 3;
                sound.volume = random.Next() % 30 + 90;
                sound.pan = splitScreen ? (view ? 0xc000 : 0x3fff) : random.Next() % 0xffff;
                result.sound = sound;
            }
            respawn();
            return result;
        }
        if (rain) {
            auto const triangle = RainTriangle(projected, history, camera);
            std::copy(triangle.begin(), triangle.end(), result.vertices.begin());
            result.vertexCount = 3;
        } else {
            result.vertices = SnowQuad(projected, camera);
            result.vertexCount = 4;
        }
        return result;
    }
}
