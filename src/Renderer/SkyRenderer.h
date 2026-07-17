#pragma once

#include "../Camera/BaseCamera.h"
#include "../Scene/GlobalLight.h"
#include "../Scene/Track.h"
#include "Models/GLCarModel.h"
#include "Shaders/SkydomeShader.h"

namespace OpenNFS {
    class TrackSkyRenderer;
    class SkyRenderer {
      public:
        explicit SkyRenderer(std::shared_ptr<LibOpenNFS::Shared::TrackSky const> const &sky = {});
        ~SkyRenderer();
        void Render(BaseCamera const &camera, GlobalLight const *light, float elapsedTime, float weatherMixFactor, FogParameters const &fog = {});

      private:
        static constexpr uint32_t SKYDOME_SCALE_FACTOR = 3000;

        // Load cloud, sun, moon and tint textures
        void _LoadAssets();
        std::unique_ptr<TrackSkyRenderer> m_trackSky;
        SkydomeShader m_skydomeShader;
        // Sphere model for skydome
        LibOpenNFS::CarGeometry m_skydomeGeom;
        GLCarModel m_skydomeModel;
        GLuint clouds1TextureID = 0, clouds2TextureID = 0, sunTextureID = 0, moonTextureID = 0, tintTextureID = 0, tint2TextureID = 0;
    };
} // namespace OpenNFS
