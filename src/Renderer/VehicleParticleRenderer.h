#pragma once
#include "Shaders/ShaderSet.h"
#include "FogParameters.h"
#include "../Camera/BaseCamera.h"
#include "../Race/VehicleParticles.h"

namespace OpenNFS {
    class VehicleParticleRenderer {
      public:
        VehicleParticleRenderer();
        ~VehicleParticleRenderer();
        VehicleParticleRenderer(VehicleParticleRenderer const &) = delete;
        VehicleParticleRenderer &operator=(VehicleParticleRenderer const &) = delete;
        void Render(BaseCamera const &camera, VehicleParticles const &particles, FogParameters const &fog);
      private:
        void Load(LibOpenNFS::ParticleAssets const &assets);
        ShaderSet m_shaders;
        GLuint *m_program{};
        GLuint m_texture{}, m_vao{}, m_buffer{};
    };
}
