#pragma once
#include "../Audio/NFS3/EnginePlayback.h"
#include "../Audio/NFS3/RainPlayback.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "../Audio/NFS4/EnginePlayback.h"
#include "../Audio/NFS4/MusicSelection.h"
#include "../Audio/NFS4/NearbyCars.h"
#include "../Audio/NFS4/StartingGridEngine.h"
#include "../Audio/NFS4/TrackPlayback.h"
#include "../Audio/OneShotBank.h"
#include "../Audio/SkidPlayback.h"
#include "../Audio/StreamingMusic.h"
#include "../Camera/CarCamera.h"
#include "../Camera/FreeCamera.h"
#include "../Camera/HermiteCamera.h"
#include "../Camera/NFS3/CanCamera.h"
#include "../Config.h"
#include "../Input/InputManager.h"
#include "../Physics/PhysicsManager.h"
#include "../Renderer/Renderer.h"
#include "../Scene/Track.h"
#include "../Util/Logger.h"
#include "Agents/PlayerAgent.h"
#include "NFS3/RaceStartSequence.h"
#include "OrbitalManager.h"
#include "RaceField.h"
#include "../UI/RacePauseMenu.h"
#include "RacerManager.h"
#include "SkidMarkSystem.h"

namespace OpenNFS {
    class RaceSession {
    public:
        RaceSession(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &onfsLogger,
                    std::vector<NfsAssetList> const &installedNFS, std::shared_ptr<Track> const &currentTrack,
                    std::shared_ptr<Car> const &currentCar, AssetData &assetData);
        ~RaceSession();

        // New state-friendly interface
        void Update(float deltaTime);
        void SetPaused(bool paused);
        bool IsPaused() const { return m_paused; }
        [[nodiscard]] bool IsFinished() const;
        [[nodiscard]] bool AssetChanged() const;
        [[nodiscard]] AssetData const &GetLoadedAssets() const {
            return m_loadedAssets;
        }

    private:
        BaseCamera &_GetActiveCamera();
        void _UpdateCameras(float deltaTime);
        void _UpdatePlayerEngineAudio();
        void _UpdateRaceField(float deltaTime);
        void _UpdateEngineAudio(NFS4::SimulationContext const &context);

        RacePauseMenu m_pauseMenu;
        bool m_paused{}, m_escapeHeld{true}, m_finished{};
        AssetData &m_loadedAssets;
        CameraMode m_activeCameraMode{CameraMode::FREE_LOOK};
        std::optional<Entity *> m_targetedEntity;

        std::shared_ptr<Track> m_track;
        std::shared_ptr<PlayerAgent> m_playerAgent;
        FreeCamera m_freeCamera;
        HermiteCamera m_hermiteCamera;
        CarCamera m_carCamera;
        NFS3::CanCamera m_canCamera;

        PhysicsManager m_physicsManager;
        Renderer m_renderer;
        RacerManager m_racerManager;
        OrbitalManager m_orbitalManager;
        SkidMarkSystem m_skidMarkSystem;
        InputManager m_inputManager;
        UIManager m_uiManager;

        ParamData m_userParams;
        uint64_t m_ticks{0}; // Engine ticks elapsed
        float m_totalTime{0};
        bool m_assetChanged{false};
        std::unique_ptr<RaceFieldTiming> m_fieldTiming;
        std::vector<double> m_roadDistances;
        double m_fieldSeconds{};
        std::shared_ptr<std::atomic<unsigned>> m_musicIntensity;
        std::unique_ptr<StreamingMusic> m_music;
        std::unique_ptr<OneShotBank> m_countdownSpeech;
        // Destroy the device before its source, so no callback outlives samples.
        std::unique_ptr<AudioOutput> m_countdownOutput;
        std::unique_ptr<NFS3::RainPlayback> m_rainSounds;
        std::unique_ptr<AudioOutput> m_rainOutput;
        std::unique_ptr<SkidPlayback> m_skidAudio;
        std::unique_ptr<AudioOutput> m_skidOutput;
        NFS3::RaceStartSequence m_startSequence;
        bool m_originalStart{};
        glm::vec3 m_previousAudioCameraPosition{};
        CameraMode m_previousAudioCameraMode{CameraMode::FREE_LOOK};
        bool m_hasAudioCameraPosition{};
        std::vector<NFS4::NearbyCar> m_nearbyAudioCandidates;
        std::array<NFS4::StartingGridEngine, 3> m_startingGridEngines{};
        NFS4::MusicRandom m_engineRandom;
        std::unique_ptr<NFS3::EnginePlayback> m_nfs3EngineAudio;
        std::unique_ptr<AudioOutput> m_nfs3EngineOutput;
        std::unique_ptr<NFS4::EnginePlayback> m_engineAudio;
        std::unique_ptr<NFS4::TrackPlayback> m_trackAudio;
        NFS4::RoadContact m_audioRoadContact;
    };
} // namespace OpenNFS
