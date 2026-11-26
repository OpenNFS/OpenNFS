#pragma once
#include "../Audio/RaceAudio.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "../Camera/RaceCameras.h"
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
#include "RaceResults.h"
#include "CircuitTiming.h"
#include "../UI/RacePauseMenu.h"
#include "RacerManager.h"
#include "SkidMarkSystem.h"
#include "VehicleParticles.h"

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
        [[nodiscard]] unsigned ActiveParticleCount() const { return m_particles.ActiveCount(); }
        [[nodiscard]] bool IsFinished() const;
        [[nodiscard]] bool AssetChanged() const;
        [[nodiscard]] std::optional<RaceResults> Results() const {
            return m_finishing && m_finished ? std::optional{m_results} : std::nullopt;
        }
        [[nodiscard]] AssetData const &GetLoadedAssets() const {
            return m_loadedAssets;
        }

    private:
        BaseCamera &_GetActiveCamera() {
            return m_cameras.Active(m_userParams, m_originalStart && m_startSequence.Waiting());
        }
        void _UpdateRaceField(float deltaTime);

        RacePauseMenu m_pauseMenu;
        bool m_paused{}, m_escapeHeld{true}, m_finished{};
        AssetData &m_loadedAssets;
        std::optional<Entity *> m_targetedEntity;

        InputManager m_inputManager;
        std::shared_ptr<Track> m_track;
        std::shared_ptr<PlayerAgent> m_playerAgent;
        RaceCameras m_cameras;

        PhysicsManager m_physicsManager;
        Renderer m_renderer;
        RacerManager m_racerManager;
        OrbitalManager m_orbitalManager;
        SkidMarkSystem m_skidMarkSystem;
        VehicleParticles m_particles;
        UIManager m_uiManager;

        ParamData m_userParams;
        uint64_t m_ticks{0}; // Engine ticks elapsed
        float m_totalTime{0};
        bool m_assetChanged{false};
        std::unique_ptr<RaceFieldTiming> m_fieldTiming;
        std::unique_ptr<CircuitTiming> m_circuitTiming;
        RaceResults m_results;
        bool m_finishing{};
        std::vector<double> m_roadDistances;
        double m_fieldSeconds{};
        NFS3::RaceStartSequence m_startSequence;
        bool m_originalStart{};
        std::unique_ptr<RaceAudio> m_audio;
    };
} // namespace OpenNFS
