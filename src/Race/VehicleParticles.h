#pragma once
#include <Entities/Particle.h>
#include <array>
#include <glm/glm.hpp>
#include <memory>
#include <span>

namespace OpenNFS {
    class CarAgent;
    class Track;
    namespace NFS4 { struct RoadScene; }

    struct WheelParticleInput {
        glm::vec3 position{}, velocity{}, right{1,0,0};
        unsigned wheel{}, surface{}, weather{};
        float speed{}, slip{}; // Slip normalized to 0..1.
        bool touching{}, wheelspin{};
    };
    struct VehicleParticle {
        glm::vec3 position{}, velocity{};
        float size{}, initialSize{}, growth{}, turns{}, spin{};
        float turbulencePhase{}, turbulenceTurns{}, turbulenceSpeed{}, turbulenceGrowth{};
        glm::vec4 colour{};
        unsigned type{}, remaining{}, lifetime{};
    };

    // Fixed 64 Hz motion / 32 Hz effect updates, independent of rendering and
    // camera visibility. A bounded pool keeps full fields predictable.
    class VehicleParticles {
      public:
        static constexpr unsigned Capacity = 600;
        explicit VehicleParticles(LibOpenNFS::ParticleAssets assets = {}) : m_assets(std::move(assets)) {}
        void Advance(std::uint64_t tick);
        void Emit(std::uint64_t tick, WheelParticleInput const &wheel);
        void UpdateNFS4(std::uint64_t tick, NFS4::RoadScene const &scene,
                       std::span<std::shared_ptr<CarAgent> const> racers);
        void UpdateNFS3(std::span<std::shared_ptr<CarAgent> const> racers);
        [[nodiscard]] auto const &Particles() const { return m_particles; }
        [[nodiscard]] auto const &Assets() const { return m_assets; }
        [[nodiscard]] unsigned ActiveCount() const;
      private:
        void Spawn(std::uint64_t tick, unsigned type, WheelParticleInput const &wheel);
        float Random();
        LibOpenNFS::ParticleAssets m_assets;
        std::array<VehicleParticle, Capacity> m_particles{};
        std::uint32_t m_random{0x50415254};
    };
}
