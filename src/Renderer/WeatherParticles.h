#pragma once

#include "../Util/NFS3Random.h"
#include "../Util/NFS3FixedTrig.h"
#include "WeatherDensity.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace OpenNFS::WeatherEffects {
    using NFS3::Random;
    using NFS3::FixedSine;
    using NFS3::FixedCosine;
    enum class ParticleGame { NFS3, HighStakes };
    enum class Precipitation { None, Rain, Snow };
    struct WeatherPoint { float x{}, y{}, z{}; };
    struct ParticleHistory {
        float screenX{-1}, screenY{-1};
        bool sheltered{}, projected{};
    };
    struct WeatherField {
        static constexpr std::size_t Capacity = 800;
        std::array<WeatherPoint, Capacity> positions{};
        std::array<ParticleHistory, Capacity> history{};
    };
    struct WeatherBounds {
        float halfWidth, bottom, top;
    };

    class WeatherParticles {
      public:
        static constexpr std::size_t ViewCount = 2;
        explicit WeatherParticles(ParticleGame game=ParticleGame::NFS3) : m_game(game) {}
        // 004dcdf0 initializes both views in interleaved particle order, even
        // in single-player mode. Keep this ordering to preserve random state.
        void Initialize(Precipitation type, Random &random, std::int32_t tick = 0) {
            m_type = type;
            m_fields = {};
            m_lastUpdate.fill(tick);
            if (type == Precipitation::None) return;
            auto const bounds = Bounds();
            auto horizontal = [&] {
                float value = random.Unit() * bounds.halfWidth;
                value = value * 2.f;
                return value - bounds.halfWidth;
            };
            auto vertical = [&] {
                float const value = random.Unit() * (bounds.top - bounds.bottom);
                return value + bounds.bottom;
            };
            for (std::size_t particle = 0; particle < WeatherField::Capacity; ++particle)
                for (auto &field : m_fields) {
                    auto &position = field.positions[particle];
                    position.x = horizontal();
                    position.y = vertical();
                    position.z = horizontal();
                }
        }
        // 004dd5e0. The caller supplies the camera's original shelter query;
        // particles retain it when respawning. Rain uses a fixed per-update
        // displacement, independent of how many ticks have elapsed.
        void Advance(std::size_t view, std::int32_t tick, WeatherPoint camera,
                         std::size_t density, bool sheltered, Random &random) {
            if (m_type == Precipitation::None) return;
            if (density > MaximumDensity()) throw std::out_of_range("Weather particle density");
            auto &field = m_fields.at(view);
            if (WeatherSubtract(tick, m_lastUpdate.at(view)) <= 1) return;
            m_lastUpdate[view] = tick;
            // Original 004dcdf0 default rain vector after fixed-point and
            // trigonometric conversion; the small X component is intentional.
            constexpr WeatherPoint rainDisplacement{1.1681955669473609e-7f, -1.1999969482421875f, -0.29998779296875f};
            constexpr WeatherPoint snowDisplacement{0, -0.1999969482421875f, 0};
            // HS 00542610 uses float/trigonometric setup rather than NFS3's
            // fixed-point conversion. Preserve the original rounded vectors.
            constexpr WeatherPoint hsRainDisplacement{-2.622683403785686e-8f,-1.2000000476837158f,-0.30000001192092896f};
            constexpr WeatherPoint hsSnowDisplacement{0,-0.20000000298023224f,0};
            auto const displacement = m_game==ParticleGame::HighStakes
                ? (m_type==Precipitation::Snow ? hsSnowDisplacement : hsRainDisplacement)
                : (m_type==Precipitation::Snow ? snowDisplacement : rainDisplacement);
            for (std::size_t i = 0; i < MaximumDensity(); ++i) {
                field.positions[i].x += displacement.x;
                field.positions[i].y += displacement.y;
                field.positions[i].z += displacement.z;
            }
            auto const bounds = Bounds();
            auto horizontal = [&] {
                float const scaled = random.Unit() * bounds.halfWidth;
                return scaled * 2.f - bounds.halfWidth;
            };
            auto vertical = [&] {
                float const scaled = random.Unit() * (bounds.top - bounds.bottom);
                return scaled + bounds.bottom;
            };
            for (std::size_t i = 0; i < density; ++i) {
                auto &position = field.positions[i];
                auto &history = field.history[i];
                if (m_type == Precipitation::Snow && !history.sheltered) {
                    auto const phase = (static_cast<std::uint32_t>(i) + static_cast<std::uint32_t>(tick)) << 8;
                    position.x += static_cast<float>(FixedSine(phase) >> 4) / 65536.f;
                    position.z += static_cast<float>(FixedCosine(phase) >> 4) / 65536.f;
                }
                WeatherPoint relative{position.x - camera.x, position.y - camera.y, position.z - camera.z};
                if (relative.y >= bounds.bottom && relative.y <= bounds.top &&
                    std::abs(relative.x) <= bounds.halfWidth && std::abs(relative.z) <= bounds.halfWidth) continue;
                history.sheltered = sheltered;
                if (relative.x > bounds.halfWidth || relative.x < -bounds.halfWidth) {
                    history.projected = false;
                    relative.x = relative.x > bounds.halfWidth ? -bounds.halfWidth : bounds.halfWidth;
                    relative.y = vertical();
                    relative.z = horizontal();
                }
                if (relative.z > bounds.halfWidth || relative.z < -bounds.halfWidth) {
                    history.projected = false;
                    // The original overwrites its Z edge coordinate with a
                    // random Z value, retaining X. Do not swap this to X.
                    relative.y = vertical();
                    relative.z = horizontal();
                }
                if (relative.y > bounds.top || relative.y < bounds.bottom) {
                    history.projected = false;
                    relative.y = relative.y > bounds.top ? bounds.bottom : bounds.top;
                    relative.x = horizontal();
                    relative.z = horizontal();
                }
                position = {camera.x + relative.x, camera.y + relative.y, camera.z + relative.z};
            }
        }
        std::int32_t LastUpdate(std::size_t view) const { return m_lastUpdate.at(view); }
        // 004dd230: camera discontinuities reseed the active field unless the
        // new camera is sheltered. Shelter flags themselves are retained.
        void ResetView(std::size_t view, WeatherPoint camera, bool sheltered, Random &random) {
            if (m_type == Precipitation::None || sheltered) return;
            auto &field = m_fields.at(view);
            auto const bounds = Bounds();
            for (std::size_t i = 0; i < MaximumDensity(); ++i) {
                auto &position = field.positions[i];
                field.history[i].projected = false;
                position.x = (random.Unit() * bounds.halfWidth * 2.f - bounds.halfWidth) + camera.x;
                position.y = (random.Unit() * (bounds.top - bounds.bottom) + bounds.bottom) + camera.y;
                position.z = (random.Unit() * bounds.halfWidth * 2.f - bounds.halfWidth) + camera.z;
            }
        }
        void ClearTrails(std::size_t view) {
            auto &field = m_fields.at(view);
            for (std::size_t i = 0; i < MaximumDensity(); ++i) field.history[i].projected = false;
        }
        WeatherBounds Bounds() const {
            return m_type == Precipitation::Snow ? WeatherBounds{20, -5, 20} : WeatherBounds{25, -5, 15};
        }
        std::size_t MaximumDensity() const {
            return m_type == Precipitation::None ? 0 : m_type == Precipitation::Rain ? 400 : 800;
        }
        WeatherField const &Field(std::size_t view) const { return m_fields.at(view); }
        WeatherField &Field(std::size_t view) { return m_fields.at(view); }
      private:
        ParticleGame m_game;
        Precipitation m_type{};
        std::array<WeatherField, ViewCount> m_fields{};
        std::array<std::int32_t, ViewCount> m_lastUpdate{};
    };
}
