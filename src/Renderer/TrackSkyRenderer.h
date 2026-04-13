#pragma once
#include "Shaders/BaseShader.h"
#include "../Camera/BaseCamera.h"
#include <Shared/HRZ/HorizonSettings.h>

namespace LibOpenNFS::Shared { struct TrackSky; }

namespace OpenNFS {
    // Original track horizon pass, with format-specific projection settings.
    class TrackSkyRenderer final : private BaseShader {
      public:
        explicit TrackSkyRenderer(LibOpenNFS::Shared::TrackSky const &sky);
        TrackSkyRenderer(TrackSkyRenderer const &) = delete;
        TrackSkyRenderer &operator=(TrackSkyRenderer const &) = delete;
        ~TrackSkyRenderer() override;
        void Render(BaseCamera const &camera);
      private:
        void bindAttributes() override {}
        void getAllUniformLocations() override;
        void customCleanup() override {}
        LibOpenNFS::Shared::HorizonSettings m_settings;
        GLuint m_texture{}, m_vertexArray{};
        GLint m_inverseProjection{}, m_cameraRotation{}, m_shape{}, m_gradient{}, m_imageLimits{}, m_flags{};
        GLint m_skyTop{}, m_skyBottom{}, m_oppositeSky{}, m_earthTop{}, m_earthBottom{}, m_panorama{};
        GLint m_stripForward{}, m_stripShape{};
    };
}
