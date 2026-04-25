#include "RaceSession.h"
#include "../Audio/NFS4/MusicSelection.h"

namespace OpenNFS {
    RaceSession::RaceSession(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &onfsLogger,
                             std::vector<NfsAssetList> const &installedNFS, std::shared_ptr<Track> const &currentTrack,
                             std::shared_ptr<Car> const &currentCar, AssetData &assetData)
        : m_loadedAssets(assetData), m_track(currentTrack),
          m_playerAgent(std::make_shared<PlayerAgent>(m_inputManager, currentCar, currentTrack)),
          m_freeCamera(m_inputManager, m_track->trackBlocks[0].position), m_hermiteCamera(m_track->centerSpline, m_inputManager),
          m_carCamera(m_inputManager), m_physicsManager(m_track),
          m_renderer(window, onfsLogger, installedNFS, m_track, m_physicsManager.debugDrawer),
          m_racerManager(m_playerAgent, m_physicsManager, m_track), m_inputManager(window) {
        m_userParams.showNFS4PhysicsDebug = Config::get().hsPhysics;
        m_userParams.drawNFS4PhysicsVectors = Config::get().hsPhysics;
        if (!Config::get().noSound && currentCar->GetNFS4Simulation() && m_track->nfsVersion==NFSVersion::NFS_4) {
            try {
                auto const carDirectory=std::filesystem::path(CAR_PATH)/"NFS_4"/currentCar->assetPath;
                auto const fallback=std::filesystem::path(m_track->basePath).parent_path().parent_path()/"audio"/"sfx";
                m_engineAudio=std::make_unique<NFS4::EnginePlayback>(carDirectory,fallback);
                m_physicsManager.SetNFS4PostTick([this] {
                    if (!m_engineAudio) return;
                    auto const *vehicle=m_playerAgent->vehicle->GetNFS4Simulation();
                    auto const &parameters=vehicle->parameters.handling.vehicle.powertrain;
                    try {
                        m_engineAudio->Update({vehicle->state.handling.powertrain.rpm,parameters.idleRPM,
                                               parameters.gears.redlineRPM,vehicle->command.throttle});
                    } catch (std::exception const &error) {
                        LOG(WARNING)<<"Engine audio stopped: "<<error.what();
                        m_engineAudio.reset();
                    }
                });
                LOG(INFO)<<"Started car-specific engine audio from "<<carDirectory.string();
            } catch (std::exception const &error) { LOG(WARNING)<<"Engine audio unavailable: "<<error.what(); }
        }
        if (!Config::get().noMusic) {
            try {
                StreamingMusic::Selection selectNext;
                if (!Config::get().musicFile.empty()) selectNext=[path=Config::get().musicFile] { return path; };
                else if (m_track->nfsVersion==NFSVersion::NFS_4) {
                    auto const directory=std::filesystem::path(m_track->basePath).parent_path().parent_path()/"audio"/"music";
                    if (std::filesystem::is_directory(directory))
                        selectNext=[directory,random=NFS4::MusicRandom{}]() mutable {
                            return directory/("game"+std::to_string(NFS4::SelectRaceSong(random.Next()))+".asf");
                        };
                }
                if (selectNext) {
                    m_music=std::make_unique<StreamingMusic>(std::move(selectNext),static_cast<float>(Config::get().musicVolume));
                    LOG(INFO) << "Started original race music";
                }
            } catch (std::exception const &error) { LOG(WARNING) << "Music unavailable: " << error.what(); }
        }
    }

    void RaceSession::_UpdateCameras(float const deltaTime) {
        if (m_inputManager.GetWindowStatus() == GAME) {
            switch (m_activeCameraMode) {
            case FOLLOW_CAR:
                // Compute MVP from keyboard and mouse, centered around a target car
                m_carCamera.FollowCar(m_racerManager.racers.at(m_renderer.GetCameraTargetVehicleID())->vehicle, deltaTime);
                break;
            case HERMITE_FLYTHROUGH:
                m_hermiteCamera.UseSpline(m_totalTime);
                break;
            case FREE_LOOK:
                // Compute the MVP matrix from keyboard and mouse input
                m_freeCamera.ComputeMatricesFromInputs(deltaTime);
                break;
            }
        }
    }

    BaseCamera &RaceSession::_GetActiveCamera() {
        if (m_userParams.attachCamToHermite) {
            m_activeCameraMode = HERMITE_FLYTHROUGH;
            return m_hermiteCamera;
        }
        if (m_userParams.attachCamToCar) {
            m_activeCameraMode = FOLLOW_CAR;
            return m_carCamera;
        }
        m_activeCameraMode = FREE_LOOK;
        return m_freeCamera;
    }

    void RaceSession::Update(float const deltaTime) {
        // Clear the screen for next input and grab focus
        m_inputManager.Scan();
        if (m_music) {
            auto const error=m_music->Error();
            if (!error.empty()) {
                LOG(WARNING) << "Music stopped: " << error;
                m_music.reset();
            }
        }

        // Update Cameras
        this->_UpdateCameras(deltaTime);

        // Set the active camera dependent upon user input and update Frustum
        auto &activeCamera{this->_GetActiveCamera()};
        activeCamera.UpdateFrustum();

        m_orbitalManager.Update(activeCamera, m_userParams.timeScaleFactor);

        if (m_inputManager.mouseLeft && m_inputManager.GetWindowStatus() == GAME) {
            std::optional targetedEntity{m_physicsManager.CheckForPicking(m_inputManager.cursorX, m_inputManager.cursorY,
                                                                          activeCamera.viewMatrix, activeCamera.projectionMatrix)};
            // Make the targeted entity 'sticky', else it vanishes after 1 frame
            if (targetedEntity.has_value()) {
                m_targetedEntity = targetedEntity;
            }
        }

        if (m_userParams.simulateCars) {
            m_racerManager.Simulate();
        }

        // Step the physics simulation
        m_physicsManager.StepSimulation(deltaTime, m_racerManager.GetRacerResidentTrackblocks());

        // Update skid mark system after physics step
        m_skidMarkSystem.Update(deltaTime, m_racerManager.racers);

        if (m_userParams.physicsDebugView) {
            m_physicsManager.GetDynamicsWorld()->debugDrawWorld();
        }

        m_assetChanged = m_renderer.Render(m_totalTime, deltaTime, activeCamera, m_hermiteCamera, m_orbitalManager.GetActiveGlobalLight(),
                                           m_userParams, m_loadedAssets, m_racerManager.racers, m_targetedEntity, &m_skidMarkSystem);

        // Draw the Game UI
        m_uiManager.Update(m_inputManager);

        // Keep track of total elapsed time
        m_totalTime += deltaTime;
        ++m_ticks;
    }

    bool RaceSession::IsFinished() const {
        return false;
    }

    bool RaceSession::AssetChanged() const {
        return m_assetChanged;
    }
} // namespace OpenNFS
