#pragma once

#include "WeatherDraw.h"
#include "WeatherDrops.h"
#include <vector>

namespace OpenNFS::WeatherEffects {
    struct WeatherSettings {
        Precipitation type{Precipitation::None};
        ParticleGame game{ParticleGame::NFS3};
        int densityPercent{100};
        std::array<std::int32_t, 4> cycleDurations{};
        int startSlice{}, endSlice{}, fadeSlices{}, sliceOffset{}, roadSlices{};
    };
    struct WeatherFrameInput {
        std::size_t view{};
        std::int32_t tick{};
        int roadSlice{}, quality{};
        WeatherPoint cameraPosition;
        WeatherProjection camera, projection;
        bool enabled{true}, sheltered{}, resetView{}, mirrored{}, dropsDisabled{}, splitScreen{};
    };
    struct WeatherFrame {
        std::vector<WeatherParticleDraw> particles;
        std::vector<RainDropSound> sounds;
        int density{}, rainIntensityPercent{};
    };

    // Stateful orchestration of 004dece0. World/camera lookup and GPU submission
    // stay outside this class; both original view slots share one random stream.
    class WeatherSystem {
      public:
        WeatherSystem(WeatherSettings settings, Random::State seed, std::int32_t tick = 0)
            : m_settings(settings), m_random(seed), m_cycle(settings.cycleDurations, tick), m_particles(settings.game) {
            m_particles.Initialize(settings.type, m_random, tick);
        }
        WeatherFrame Frame(WeatherFrameInput const &input) {
            WeatherFrame result;
            if (!input.enabled || m_settings.type == Precipitation::None) return result;
            if (input.view >= WeatherParticles::ViewCount) throw std::out_of_range("Weather view");
            if (input.resetView) {
                m_particles.ResetView(input.view, input.cameraPosition, input.sheltered, m_random);
                for (auto &drop : m_drops.Drops(input.view)) drop.remainingUpdates = 0;
            }
            int const maximum = static_cast<int>(m_particles.MaximumDensity());
            int density = WeatherSectionDensity(maximum, input.roadSlice, m_settings.startSlice,
                m_settings.endSlice, m_settings.fadeSlices, m_settings.sliceOffset, m_settings.roadSlices);
            density = m_cycle.Density(density, input.tick);
            if (input.quality == 1) density /= 2;
            else if (input.quality == 2) density /= 4;
            if (density < 0 || density > maximum) throw std::out_of_range("Weather density");
            if (WeatherSubtract(input.tick, m_particles.LastUpdate(input.view)) > 1)
                m_drops.Advance(input.view);
            m_particles.Advance(input.view, input.tick, input.cameraPosition, density, input.sheltered, m_random);
            if (m_settings.type == Precipitation::Rain) {
                if (input.resetView || m_mirrored[input.view] != input.mirrored) m_particles.ClearTrails(input.view);
                m_mirrored[input.view] = input.mirrored;
            }
            // HS updates the field before applying the INI drawing percentage.
            if (m_settings.game==ParticleGame::HighStakes)
                density=density*std::clamp(m_settings.densityPercent,0,100)/100;
            result.density=density;
            auto &field = m_particles.Field(input.view);
            int unsheltered = 0;
            result.particles.reserve(density);
            for (int i = 0; i < density; ++i) {
                if (!field.history[i].sheltered) ++unsheltered;
                auto const projected = ProjectWeatherPoint(field.positions[i], input.projection);
                auto particle = DrawWeatherParticle(m_settings.type, input.view, field.positions[i], field.history[i],
                    projected, input.cameraPosition, input.camera, m_drops, input.dropsDisabled, input.splitScreen, m_random);
                if (particle.sound) result.sounds.push_back(*particle.sound);
                if (particle.vertexCount) result.particles.push_back(particle);
            }
            if (m_settings.type == Precipitation::Rain) result.rainIntensityPercent = unsheltered * 100 / maximum;
            return result;
        }
        // Screen drops are submitted in a separate pass in the original game.
        std::vector<WeatherDropQuad> DropGeometry(std::size_t view, WeatherProjection const &projection) const {
            std::vector<WeatherDropQuad> result;
            for (auto const &drop : m_drops.Drops(view))
                if (drop.remainingUpdates != 0) result.push_back(DropQuad(drop, m_settings.type, projection));
            return result;
        }
        WeatherParticles const &Particles() const { return m_particles; }
        WeatherDrops const &Drops() const { return m_drops; }
        Random::State const &RandomState() const { return m_random.GetState(); }
      private:
        WeatherSettings m_settings;
        Random m_random;
        WeatherCycle m_cycle;
        WeatherParticles m_particles;
        WeatherDrops m_drops;
        std::array<bool, WeatherParticles::ViewCount> m_mirrored{};
    };
}
