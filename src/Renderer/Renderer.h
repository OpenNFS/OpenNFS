#pragma once

#include <backends/imgui_impl_glfw.h>
#include <optional>

#include "../Camera/HermiteCamera.h"
#include "../Camera/TrackContact.h"
#include "../Config.h"
#include "../Race/Agents/CarAgent.h"
#include "../Scene/Entity.h"
#include "../Scene/GlobalLight.h"
#include "../Scene/Track.h"
#include "../UI/UIManager.h"
#include "../Util/Logger.h"

#include "CarRenderer.h"
#include "DebugRenderer.h"
#include "MiniMapRenderer.h"
#include "RaceHudRenderer.h"
#include "RearViewTarget.h"
#include "GfxTextRenderer.h"
#include "VehicleParticleRenderer.h"
#include "../Race/NFS3/RaceStartSequence.h"
#include "ShadowMapRenderer.h"
#include "SkidMarkRenderer.h"
#include "SkyRenderer.h"
#include "TrackRenderer.h"
#include "WeatherRenderer.h"
#include "NFS3/FogDistance.h"

namespace OpenNFS {
    // Forward declarations
    struct VehicleTrails;
    class SkidMarkSystem;

    struct VisibleSet {
        std::vector<std::shared_ptr<Entity>> entities;
        std::vector<BaseLight const *> lights;
    };

    class Renderer {
      public:
        Renderer(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &onfsLogger,
                 std::vector<NfsAssetList> installedNFS, std::shared_ptr<Track> const &currentTrack,
                 std::shared_ptr<BulletDebugDrawer> const &debugDrawer);

        static void GlfwError(int const id, char const *description) {
            LOG(WARNING) << description << " id: " << id;
        }

        static void WindowSizeCallback(GLFWwindow *window, int const width, int const height) {
            Config::get().windowSizeX = width;
            Config::get().windowSizeY = height;
        }

        static std::shared_ptr<GLFWwindow> InitOpenGL(std::string const &windowName);
        static void Shutdown();
        static void _DrawMetadata(Entity const *targetEntity);
        bool Render(float totalTime, float deltaTime, BaseCamera const &activeCamera, HermiteCamera const &hermiteCamera,
                    GlobalLight const *activeLight, ParamData &userParams, AssetData &loadedAssets,
                    std::vector<std::shared_ptr<CarAgent>> const &racers, std::optional<Entity *> targetedEntity,
                    SkidMarkSystem const *skidMarkSystem = nullptr, std::optional<RaceStanding> const &standing = {},
                    NFS3::RaceStartFrame const *startFrame = nullptr, std::optional<CameraTrackContact> cameraContact = {},
                    std::span<RaceFieldEntry const> field = {}, VehicleParticles const *particles = nullptr);
        [[nodiscard]] uint32_t GetCameraTargetVehicleID() const;
        [[nodiscard]] std::span<NFS3::RainDropSound const> WeatherSounds() const { return m_weatherSounds; }
        [[nodiscard]] int RainIntensity() const { return m_rainIntensity; }
        static void NewFrame();
        static void EndFrame();
        void CycleMap() {
            m_miniMapRenderer.CycleMode();
        }
        void ZoomMap(int direction) {
            m_miniMapRenderer.Zoom(direction);
        }

      private:
        GLuint _RenderRearView(BaseCamera const &activeCamera, GlobalLight const *activeLight, ParamData const &userParams,
                               std::vector<std::shared_ptr<CarAgent>> const &racers, HudRectangle const &rectangle,
                               float totalTime, SkidMarkSystem const *skidMarkSystem, VehicleParticles const *particles);
        void _RenderWeather(BaseCamera const &camera, float elapsed);
        void _UpdateFog(BaseCamera const &camera, bool renderSky, int highStakesFogMode,
                        std::optional<CameraTrackContact> cameraContact);
        bool _DrawMenuBar(AssetData &loadedAssets) const;
        void _DrawDebugUI(ParamData &userParams, float deltaTime, BaseCamera const &camera);
        static std::vector<uint32_t> _GetLocalTrackBlockIDs(std::shared_ptr<Track> const &track, BaseCamera const &camera);
        void _FrustumCull(BaseCamera const &camera, GlobalLight const *globalLight,
                          std::shared_ptr<CarAgent> const &racer, ParamData const &userParams, VisibleSet *output = nullptr);

        std::shared_ptr<GLFWwindow> m_window;
        std::shared_ptr<Logger> m_logger;
        std::vector<NfsAssetList> m_nfsAssetList;
        std::shared_ptr<Track> m_track;
        VisibleSet m_visibleSet;
        VisibleSet m_rearVisibleSet;
        std::vector<unsigned> m_cullStack;
        uint32_t m_cameraTargetVehicleID{0};
        uint32_t m_dbgVizShadowMapCascadeID{0};
        uint32_t m_numRacers{0};

        TrackRenderer m_trackRenderer;
        CarRenderer m_carRenderer;
        SkyRenderer m_skyRenderer;
        ShadowMapRenderer m_shadowMapRenderer;
        DebugRenderer m_debugRenderer;
        MiniMapRenderer m_miniMapRenderer;
        RaceHudRenderer m_raceHudRenderer;
        RearViewTarget m_rearView;
        GfxTextRenderer m_gfxTextRenderer;
        VehicleParticleRenderer m_particleRenderer;
        SkidMarkRenderer m_skidMarkRenderer;
        WeatherRenderer m_weatherRenderer;
        std::unique_ptr<NFS3::WeatherSystem> m_weather;
        glm::vec3 m_weatherCamera{};
        bool m_weatherFirstFrame{true};
        std::vector<NFS3::RainDropSound> m_weatherSounds;
        int m_rainIntensity{};
        NFS3::FogDistance m_fogDistance;
        FogParameters m_fog;
        FogParameters m_skyFog;
        int m_cameraRoadSlice{-1};
        bool m_cameraPolygonCovered{};

        // Smoothed deltatime for stable FPS display
        static constexpr size_t kDeltaTimeHistorySize = 60; // Average over 60 frames
        std::array<float, kDeltaTimeHistorySize> m_deltaTimeHistory{};
        size_t m_deltaTimeHistoryIndex{0};
    };
} // namespace OpenNFS
