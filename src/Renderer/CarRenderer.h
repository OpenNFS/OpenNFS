#pragma once

#include "../Camera/BaseCamera.h"
#include "../Physics/Car.h"
#include "../Scene/GlobalLight.h"
#include "Shaders/CarShader.h"
#include "VehicleLampRenderer.h"

namespace OpenNFS {
    class CarRenderer {
      public:
        explicit CarRenderer() = default;
        ~CarRenderer();
        void SetEnvironmentMap(LibOpenNFS::Shared::SkyImage const &image) { m_carShader.SetEnvironmentMap(image); }
        void Render(std::shared_ptr<Car> const &car, BaseCamera const &camera, std::vector<BaseLight const *> const &trackLights,
                    GLuint shadowMapArrayID, bool showroom = false, FogParameters const &fog = {});

      private:
        // Create and compile our GLSL programs from the shaders
        CarShader m_carShader;
        VehicleLampRenderer m_lamps;
        std::shared_ptr<LibOpenNFS::Car::MetaData::Cockpit const> m_cockpit;
        GLuint m_cockpitTexture{};
        std::vector<GLCarModel> m_cockpitModels;
        void PrepareCockpit(std::shared_ptr<LibOpenNFS::Car::MetaData::Cockpit const> const &cockpit);
    };
} // namespace OpenNFS
