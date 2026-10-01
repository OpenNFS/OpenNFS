#include "RaceSession.h"
#include "../Audio/NFS3/RaceMusic.h"
#include "../Audio/NFS3/RainSound.h"
#include "../Audio/NFS4/BankAssets.h"
#include "../Audio/NFS4/CameraListener.h"
#include "../Audio/NFS4/MusicSelection.h"
#include "../Audio/NFS4/NearbyVoice.h"
#include "../Camera/CameraBlend.h"
#include "../Physics/NFS3/NFS3Simulation.h"
#include "NFS3/WheelEffects.h"
#include "NFS4/WheelEffects.h"
#include "RaceTelemetry.h"
#include <Shared/HRZ/TrackSky.h>
#include <bit>
#include <limits>

namespace OpenNFS {
    RaceSession::RaceSession(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &onfsLogger,
                             std::vector<NfsAssetList> const &installedNFS, std::shared_ptr<Track> const &currentTrack,
                             std::shared_ptr<Car> const &currentCar, AssetData &assetData)
        : m_loadedAssets(assetData), m_track(currentTrack),
          m_playerAgent(std::make_shared<PlayerAgent>(m_inputManager, currentCar, currentTrack)),
          m_freeCamera(m_inputManager, m_track->trackBlocks[0].position), m_hermiteCamera(m_track->centerSpline, m_inputManager),
          m_carCamera(m_inputManager), m_canCamera(m_inputManager), m_physicsManager(m_track),
          m_renderer(window, onfsLogger, installedNFS, m_track, m_physicsManager.debugDrawer),
          m_racerManager(m_playerAgent, m_physicsManager, m_track), m_inputManager(window) {
        m_orbitalManager.Configure(m_track->sky.get(), m_track->conditions.night, m_track->conditions.weather);
        AudioOutput::SetEffectsVolume(Config::get().effectsVolume);
        m_originalStart = m_track->nfsVersion == NFSVersion::NFS_3;
        if (m_track->conditions.night)
            for (auto const &racer : m_racerManager.racers) racer->vehicle->vehicleState.headlightsActive = true;
        if (m_track->nfsVersion == NFSVersion::NFS_3)
            m_canCamera.Load(m_track->cameraAnimation, m_track->cameraAnimationTicksPerFrame);
        if (Config::get().effectsVolume > 0 && m_track->nfsVersion == NFSVersion::NFS_3) {
            try {
                auto const path = std::filesystem::path(m_track->basePath).parent_path().parent_path() /
                                  "audio/speech/english/cnteng.bnk";
                m_countdownSpeech = std::make_unique<OneShotBank>(LibOpenNFS::Shared::EaSoundBank(path));
                m_countdownOutput = std::make_unique<AudioOutput>(*m_countdownSpeech, OneShotBank::OutputRate);
            } catch (std::exception const &error) {
                m_countdownSpeech.reset();
                LOG(WARNING) << "Countdown speech unavailable: " << error.what();
            }
        }
        if (Config::get().effectsVolume > 0 && (m_track->nfsVersion==NFSVersion::NFS_3 || m_track->nfsVersion==NFSVersion::NFS_4) && m_track->conditions.weather &&
            m_track->sky && m_track->sky->weather.type==LibOpenNFS::Shared::TrackPrecipitation::Rain) {
            try {
                auto const path=std::filesystem::path(m_track->basePath).parent_path().parent_path()/"audio/sfx/rain.bnk";
                m_rainSounds=std::make_unique<NFS3::RainPlayback>(LibOpenNFS::Shared::EaSoundBank(path),
                    m_track->nfsVersion==NFSVersion::NFS_4 ? RainGame::HighStakes : RainGame::NFS3);
                m_rainOutput=std::make_unique<AudioOutput>(*m_rainSounds,NFS3::RainPlayback::OutputRate);
            } catch (std::exception const &error) {
                m_rainSounds.reset();
                LOG(WARNING)<<"Rain impacts unavailable: "<<error.what();
            }
        }
        if (Config::get().effectsVolume > 0 && currentCar->GetNFS4Simulation() && m_track->nfsVersion==NFSVersion::NFS_4) {
            try {
                auto const carDirectory=std::filesystem::path(CAR_PATH)/"NFS_4"/currentCar->assetPath;
                auto const fallback=std::filesystem::path(m_track->basePath).parent_path().parent_path()/"audio"/"sfx";
                std::vector<std::filesystem::path> racerDirectories;
                for (auto const &racer : m_racerManager.racers)
                    racerDirectories.push_back(std::filesystem::path(CAR_PATH)/"NFS_4"/racer->vehicle->assetPath);
                m_engineAudio=std::make_unique<NFS4::EnginePlayback>(carDirectory,fallback,racerDirectories);
                m_nearbyAudioCandidates.reserve(m_racerManager.racers.size());
                LOG(INFO)<<"Started car-specific engine audio from "<<carDirectory.string();
            } catch (std::exception const &error) { LOG(WARNING)<<"Engine audio unavailable: "<<error.what(); }
        }
        if (Config::get().effectsVolume > 0 && currentCar->assetData.tag == NFSVersion::NFS_3) {
            try {
                auto bank = std::filesystem::path(CAR_PATH) / "NFS_3" / currentCar->assetPath / "car.bnk";
                if (!std::filesystem::is_regular_file(bank))
                    bank = std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/audio/sfx/gencar.bnk";
                m_nfs3EngineAudio = std::make_unique<NFS3::EnginePlayback>(bank);
                for (auto const &racer : m_racerManager.racers) {
                    if (racer == m_playerAgent) continue;
                    auto nearbyBank = std::filesystem::path(CAR_PATH) / "NFS_3" / racer->vehicle->assetPath / "ocar.bnk";
                    if (!std::filesystem::is_regular_file(nearbyBank))
                        nearbyBank = std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/audio/sfx/genocar.bnk";
                    try { m_nfs3EngineAudio->AddNearby(nearbyBank); }
                    catch (std::exception const &error) { LOG(WARNING) << "Opponent engine unavailable: " << error.what(); }
                }
                _UpdatePlayerEngineAudio();
                m_nfs3EngineOutput = std::make_unique<AudioOutput>(*m_nfs3EngineAudio, NFS3::EnginePlayback::OutputRate);
                LOG(INFO) << "Started NFS3 player engine audio from " << bank.string();
            } catch (std::exception const &error) {
                m_nfs3EngineAudio.reset();
                LOG(WARNING) << "NFS3 engine audio unavailable: " << error.what();
            }
        }
        m_physicsManager.SetNFS4PostTick([this](NFS4::SimulationContext const &context) {
            _UpdateEngineAudio(context);
            if (auto const *scene = m_physicsManager.GetNFS4RoadScene())
                m_skidMarkSystem.UpdateNFS4(context.tick, *scene, *m_track, m_racerManager.racers);
        });
        m_physicsManager.SetNFS3PostTick([this] {
            m_skidMarkSystem.UpdateNFS3(*m_track, m_racerManager.racers);
            _UpdatePlayerEngineAudio();
        });
        if (Config::get().effectsVolume > 0 && m_track->nfsVersion == NFSVersion::NFS_4 && m_physicsManager.GetNFS4RoadScene()) {
            try {
                auto scene = NFS4::TrackAudioFromAssets(*m_track);
                auto const directory = std::filesystem::path(m_track->basePath).parent_path().parent_path() / "audio" / "sfx";
                auto const bank = directory / NFS4::TrackSoundBankName(scene.originalTrack, m_track->conditions.night, m_track->conditions.weather);
                m_trackAudio = std::make_unique<NFS4::TrackPlayback>(std::move(scene), bank);
                LOG(INFO) << "Started static track audio from " << bank.string();
            } catch (std::exception const &error) { LOG(WARNING) << "Track audio unavailable: " << error.what(); }
        }
        if (Config::get().effectsVolume > 0) {
            auto const directory = std::filesystem::path(RESOURCE_PATH) /
                                   (m_track->nfsVersion == NFSVersion::NFS_4 ? "NFS_4/data/audio/sfx" : "NFS_3/gamedata/audio/sfx");
            try {
                m_skidAudio = std::make_unique<SkidPlayback>(directory / "gen.bnk", m_racerManager.racers.size());
                m_skidOutput = std::make_unique<AudioOutput>(*m_skidAudio, SkidPlayback::OutputRate);
            } catch (std::exception const &error) {
                LOG(WARNING) << "Skid audio unavailable: " << error.what();
            }
        }
        if (Config::get().musicVolume > 0) {
            try {
                StreamingMusic::Selection selectNext;
                if (m_track->nfsVersion==NFSVersion::NFS_4) {
                    auto const directory=std::filesystem::path(m_track->basePath).parent_path().parent_path()/"audio"/"music";
                    if (std::filesystem::is_directory(directory))
                        selectNext=[directory,random=NFS4::MusicRandom{}]() mutable {
                            return directory/("game"+std::to_string(NFS4::SelectRaceSong(random.Next()))+".asf");
                        };
                }
                if (m_track->nfsVersion == NFSVersion::NFS_3) {
                    auto const directory = std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/audio/pc";
                    auto const song = NFS3::RaceMusicPath(directory, m_track->tag, Config::get().opponents.seed);
                    m_musicIntensity = std::make_shared<std::atomic<unsigned>>(0);
                    m_music = std::make_unique<StreamingMusic>(NFS3::RaceMusicSelection(song, m_musicIntensity),
                        static_cast<float>(Config::get().musicVolume));
                    LOG(INFO) << "Started NFS3 dynamic race music: " << song.string();
                }
                if (selectNext) {
                    m_music=std::make_unique<StreamingMusic>(std::move(selectNext),static_cast<float>(Config::get().musicVolume));
                    LOG(INFO) << "Started original race music";
                }
            } catch (std::exception const &error) { LOG(WARNING) << "Music unavailable: " << error.what(); }
        }
    }

    RaceSession::~RaceSession() {
        AudioOutput::SetEffectsPaused(false);
        if (m_music) LOG(INFO) << "Race music: " << m_music->PlayedFrames() << " audio frames consumed";
        m_physicsManager.SetNFS4PostTick({});
        m_physicsManager.SetNFS3PostTick({});
        if (m_trackAudio) {
            auto const stats = m_trackAudio->Stats();
            LOG(INFO) << "Race track audio: " << stats.audibleFrames << " audible frames, " << stats.requests << " requests, "
                      << stats.starts << " starts, " << stats.failedStarts << " failed starts, " << stats.droppedUpdates << " dropped updates";
        }
        if (m_engineAudio) {
            LOG(INFO) << "Race engine audio: " << m_engineAudio->AudibleFrames() << " audible frames, "
                      << m_engineAudio->NearbyAudibleFrames() << " nearby-car frames, "
                      << m_engineAudio->DroppedUpdates() << " dropped control updates";
        }
    }

    void RaceSession::_UpdatePlayerEngineAudio() {
        if (!m_nfs3EngineAudio) return;
        auto const &car = *m_playerAgent->vehicle;
        auto const state = ReadRaceTelemetry(car);
        // Bullet has not stepped during the opening camera animation. The
        // engine should already idle while the grid is waiting to start.
        int const rpm = state.rpm > 0 ? state.rpm : static_cast<int>(car.assetData.physicsData.engineMinimumRpm);
        m_nfs3EngineAudio->Update(rpm, state.redlineRpm,
            static_cast<std::uint8_t>(std::clamp(state.throttle, 0.f, 1.f) * 255.f), state.airborneTicks);
    }

    void RaceSession::_UpdateEngineAudio(NFS4::SimulationContext const &context) {
        // Physics integrates at 64 Hz; audio controls and handling advance at 32 Hz.
        if (!m_engineAudio || (context.tick & 1u)) return;
        auto const *vehicle=m_playerAgent->vehicle->GetNFS4Simulation();
        auto const &parameters=vehicle->parameters.handling.vehicle.powertrain;
        try {
            NFS4::EngineAudioInput input{vehicle->state.handling.powertrain.rpm, parameters.idleRPM,
                                        parameters.gears.redlineRPM, vehicle->command.throttle};
            auto const &camera = _GetActiveCamera();
            auto const listener = NFS4::ListenerFromView(camera.position, camera.viewMatrix);
            auto const &body = vehicle->state.collision.body;
            NFS4::AudioVector const source{body.position.x, body.position.y, body.position.z};
            NFS4::AudioVector const sourceVelocity{body.velocity.x, body.velocity.y, body.velocity.z};
            NFS4::AudioVector const sourceForward{body.basis[6], body.basis[7], body.basis[8]};
            NFS4::AudioVector listenerVelocity{};
            if (m_activeCameraMode == FOLLOW_CAR) {
                auto const target = m_racerManager.racers.at(m_renderer.GetCameraTargetVehicleID())->vehicle;
                if (auto const *followed = target->GetNFS4Simulation()) {
                    auto const &velocity = followed->state.collision.body.velocity;
                    listenerVelocity = {velocity.x, velocity.y, velocity.z};
                }
            } else if (m_hasAudioCameraPosition && m_previousAudioCameraMode == m_activeCameraMode) {
                // Original 00427320 uses 32 times the listener delta.
                listenerVelocity = NFS4::OriginalAudioVector((camera.position - m_previousAudioCameraPosition) * 32.f);
            }
            m_previousAudioCameraPosition = camera.position;
            m_previousAudioCameraMode = m_activeCameraMode;
            m_hasAudioCameraPosition = true;
            int const distance = NFS4::ListenerDistance(listener.position, source);
            input.distanceControl = std::bit_cast<std::int32_t>(std::uint32_t(distance) * std::uint32_t(distance));
            input.directionControl = distance ? NFS4::ListenerDirectionProjection(listener.position, source, sourceForward) / distance : 0;
            input.panControl = NFS4::ListenerPan(listener.position, listener.right, listener.forward, source, false);
            input.rateControl = NFS4::ListenerDoppler(listener.position, source, &sourceVelocity, &listenerVelocity);
            m_nearbyAudioCandidates.clear();
            for (std::size_t index = 0; index < m_racerManager.racers.size(); ++index) {
                auto const &racer = m_racerManager.racers[index];
                auto const *simulation = racer->vehicle->GetNFS4Simulation();
                if (!simulation) continue;
                auto const &position = simulation->state.collision.body.position;
                m_nearbyAudioCandidates.push_back({static_cast<std::uint32_t>(index + 1),
                    NFS4::ListenerDistance(listener.position, {position.x, position.y, position.z}),
                    racer == m_playerAgent, false, true});
            }
            auto const nearby = NFS4::SelectNearbyCars(m_nearbyAudioCandidates, 1, 0, 4);
            for (unsigned rank = 0; rank < nearby.count; ++rank) {
                auto const &selected = nearby.slots[rank];
                auto const *other = m_racerManager.racers[selected.id - 1]->vehicle->GetNFS4Simulation();
                auto const &otherBody = other->state.collision.body;
                NFS4::AudioVector const position{otherBody.position.x, otherBody.position.y, otherBody.position.z};
                NFS4::AudioVector const velocity{otherBody.velocity.x, otherBody.velocity.y, otherBody.velocity.z};
                auto &sound = input.nearby[rank];
                sound.active = true;
                sound.carIndex = selected.id - 1;
                sound.distanceSquared = selected.distanceSquared;
                sound.pan = NFS4::ListenerPan(listener.position, listener.right, listener.forward, position, false);
                sound.doppler = NFS4::ListenerDoppler(listener.position, position, &velocity, &listenerVelocity);
                if (sound.doppler < 0) {
                    sound.active = false;
                    continue;
                }
                auto const redline = other->parameters.handling.vehicle.powertrain.gears.redlineRPM;
                int const tick = std::bit_cast<std::int32_t>(context.tick);
                if (tick < context.raceStartTick && rank < m_startingGridEngines.size()) {
                    sound.pitch = NFS4::AdvanceStartingGridEngine(m_startingGridEngines[rank], rank, redline,
                                                                 tick, context.raceStartTick, m_engineRandom);
                } else if (std::int64_t(tick) < std::int64_t(context.raceStartTick) - 192) {
                    sound.pitch = 54; // Original fourth-slot early-grid fallback: 64 - 10.
                } else {
                    sound.pitch = NFS4::NearbyEnginePitch(other->state.handling.powertrain.rpm, redline);
                }
            }
            m_engineAudio->Update(input);
        } catch (std::exception const &error) {
            LOG(WARNING)<<"Engine audio stopped: "<<error.what();
            m_engineAudio.reset();
        }
    }

    void RaceSession::_UpdateCameras(float const deltaTime) {
        if (m_originalStart && m_startSequence.Waiting()) {
            m_canCamera.interiorVehicle = nullptr;
            m_carCamera.FollowCar(m_playerAgent->vehicle, deltaTime, false);
            if (m_canCamera.Available()) {
                constexpr unsigned BlendTicks = 48; // Three quarters of a second at 64 Hz.
                unsigned const tick = m_startSequence.Frame().tick;
                unsigned const blendStart = std::min(m_canCamera.EndTick(), unsigned(NFS3::kRaceStartTick) - BlendTicks);
                auto const origin = m_playerAgent->vehicle->GetVehicleRigidBody()->getWorldTransform().getOrigin();
                m_canCamera.Sample(std::min(tick, blendStart ? blendStart - 1 : 0), false,
                    {origin.x(), origin.y(), origin.z()});
                if (tick >= blendStart) {
                    m_canCamera.interiorVehicle = m_carCamera.interiorVehicle;
                    auto const pose = BlendCamera(m_canCamera.viewMatrix, m_carCamera.viewMatrix,
                        float(tick - blendStart) / BlendTicks);
                    m_canCamera.position = pose.position;
                    m_canCamera.viewMatrix = pose.view;
                }
            }
            return;
        }
        if (m_inputManager.GetWindowStatus() == GAME) {
            switch (m_activeCameraMode) {
            case FOLLOW_CAR:
                // Compute MVP from keyboard and mouse, centered around a target car
                m_carCamera.FollowCar(m_racerManager.racers.at(m_renderer.GetCameraTargetVehicleID())->vehicle, deltaTime);
                break;
            case HERMITE_FLYTHROUGH:
                m_hermiteCamera.UseSpline(m_totalTime);
                break;
            case CAN_FLYTHROUGH: {
                m_canCamera.interiorVehicle = nullptr;
                auto const car = m_racerManager.racers.at(m_renderer.GetCameraTargetVehicleID())->vehicle;
                auto const origin = car->GetVehicleRigidBody()->getWorldTransform().getOrigin();
                m_canCamera.Sample(static_cast<unsigned>(m_totalTime * 64.f), true,
                                   {origin.x(), origin.y(), origin.z()});
                break;
            }
            case FREE_LOOK:
                // Compute the MVP matrix from keyboard and mouse input
                m_freeCamera.ComputeMatricesFromInputs(deltaTime);
                break;
            }
        }
    }

    BaseCamera &RaceSession::_GetActiveCamera() {
        if (m_originalStart && m_startSequence.Waiting()) {
            m_activeCameraMode = m_canCamera.Available() ? CAN_FLYTHROUGH : FOLLOW_CAR;
            return m_canCamera.Available() ? static_cast<BaseCamera &>(m_canCamera) : static_cast<BaseCamera &>(m_carCamera);
        }
        if (m_userParams.attachCamToHermite) {
            if (m_canCamera.Available()) {
                m_activeCameraMode = CAN_FLYTHROUGH;
                return m_canCamera;
            }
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

    void RaceSession::_UpdateRaceField(float deltaTime) {
        auto const &road = m_track->virtualRoad;
        if (road.size() < 2)
            return;
        if (!m_fieldTiming) {
            m_roadDistances.push_back(0.);
            for (std::size_t i = 0; i < road.size(); ++i)
                m_roadDistances.push_back(m_roadDistances.back() + glm::distance(road[i].position, road[(i + 1) % road.size()].position));
            m_fieldTiming = std::make_unique<RaceFieldTiming>(m_roadDistances.back());
        }
        m_fieldSeconds += std::max(0.f, deltaTime);
        std::vector<double> distances;
        std::vector<std::string> names;
        std::vector<std::array<float, 3>> colours;
        for (auto const &racer : m_racerManager.racers) {
            auto const position = racer->vehicle->carBodyModel.position;
            float closest = std::numeric_limits<float>::max();
            double distance = 0.;
            for (std::size_t i = 0; i < road.size(); ++i) {
                auto const edge = road[(i + 1) % road.size()].position - road[i].position;
                float const lengthSquared = glm::dot(edge, edge);
                if (lengthSquared < .001f)
                    continue;
                float const fraction = std::clamp(glm::dot(position - road[i].position, edge) / lengthSquared, 0.f, 1.f);
                auto const offset = position - (road[i].position + edge * fraction);
                float const squared = glm::dot(offset, offset);
                if (squared < closest) {
                    closest = squared;
                    distance = m_roadDistances[i] + fraction * (m_roadDistances[i + 1] - m_roadDistances[i]);
                }
            }
            distances.push_back(distance);
            names.push_back(racer == m_playerAgent ? "PLAYER" : racer->name);
            auto const colour = racer->vehicle->vehicleState.colour;
            colours.push_back({colour.r, colour.g, colour.b});
        }
        m_fieldTiming->Update(m_fieldSeconds, distances, names, colours);
    }

    void RaceSession::SetPaused(bool paused) {
        m_paused = paused;
        m_inputManager.SetDrivingCapture(!paused);
        AudioOutput::SetEffectsPaused(paused);
        if (paused) m_pauseMenu.Reset();
    }

    void RaceSession::Update(float deltaTime) {
        m_inputManager.Scan(!m_paused);
        if (m_inputManager.escape && !m_escapeHeld) {
            if (!m_paused) SetPaused(true);
            else if (m_pauseMenu.Back()) SetPaused(false);
        }
        m_escapeHeld = m_inputManager.escape;
        // A paused frame still renders and processes UI, but contributes no time
        // to physics, AI, race rules, CAN, weather or track animation.
        if (m_paused) deltaTime = 0.f;
        if (!m_paused && m_inputManager.cycleCamera) {
            m_carCamera.CycleView();
            m_userParams.attachCamToCar = true;
            m_userParams.attachCamToHermite = false;
        }
        if (m_inputManager.cycleMap)
            m_renderer.CycleMap();
        if (m_inputManager.mapZoom)
            m_renderer.ZoomMap(m_inputManager.mapZoom);
        float simulationTime = deltaTime;
        if (m_originalStart) {
            bool const waiting = m_startSequence.Waiting();
            simulationTime = m_startSequence.Advance(deltaTime, [this](NFS3::StartSignalEvent const &event) {
                if (m_countdownSpeech && !m_countdownSpeech->Play(event.soundIndex))
                    LOG(WARNING) << "Countdown speech request dropped";
            });
            if (waiting && !m_startSequence.Waiting()) {
                m_userParams.attachCamToHermite = false;
                m_userParams.attachCamToCar = true;
            }
            // NFS3 now owns original tick-zero handling and integration gates.
            // Other backends on an NFS3 track still begin simulation at GO.
            if (m_playerAgent->vehicle->GetNFS3Simulation()) simulationTime = deltaTime;
        }
        if (m_musicIntensity) {
            // Host speed-to-intensity mapping; the original game's exact control
            // calculation is not recovered. MAP branches remain asset-authored.
            constexpr float FullIntensitySpeedKmh = 200.f;
            float const speed = std::abs(m_playerAgent->vehicle->GetSpeedKmHour());
            m_musicIntensity->store(static_cast<unsigned>(std::clamp(speed / FullIntensitySpeedKmh * 100.f, 0.f, 100.f)),
                std::memory_order_relaxed);
        }
        if (m_music) {
            auto const error=m_music->Error();
            if (!error.empty()) {
                LOG(WARNING) << "Music stopped: " << error;
                m_music.reset();
            }
        }

        // Controllers and tyre trails see completed simulation poses. Only the
        // renderer and its camera use the interpolated presentation pose.
        m_physicsManager.RestoreSimulationMeshes();
        if (simulationTime > 0.f) {
            m_racerManager.Simulate(m_userParams.simulateCars);
            m_physicsManager.StepSimulation(simulationTime, m_racerManager.GetRacerResidentTrackblocks());
            m_skidMarkSystem.Update(simulationTime, m_racerManager.racers);
        } else
            m_physicsManager.UpdateTrackPresentation(deltaTime);
        if (!m_paused && !m_playerAgent->vehicle->GetNFS3Simulation()) _UpdatePlayerEngineAudio();
        _UpdateRaceField(m_originalStart && m_startSequence.Waiting() ? 0.f : simulationTime);
        m_physicsManager.InterpolateVehicleMeshes();

        // Select and update the camera after the car pose for this frame.
        auto &activeCamera{this->_GetActiveCamera()};
        if (!m_paused) this->_UpdateCameras(deltaTime);

        // Set the active camera dependent upon user input and update Frustum
        activeCamera.UpdateFrustum();
        if (!m_paused && m_skidAudio) {
            glm::vec3 const right{activeCamera.viewMatrix[0][0], activeCamera.viewMatrix[1][0], activeCamera.viewMatrix[2][0]};
            for (std::size_t index = 0; index < m_racerManager.racers.size(); ++index) {
                auto const &car = *m_racerManager.racers[index]->vehicle;
                float strength = 0.f;
                for (unsigned wheel = 0; wheel < 4; ++wheel) {
                    if (auto simulation = car.GetNFS3Simulation()) {
                        auto const &state = simulation->State();
                        auto const &contact = simulation->WheelContacts()[wheel];
                        float const effect = NFS3::WheelEffectStrength(state.tires.frontSkid, state.tires.rearSkid, wheel,
                                                                       simulation->Airborne(), simulation->RoadAlignment());
                        if (contact.onPolygon && NFS3::EmitsWheelMark(effect, contact.surface, unsigned(simulation->WeatherCondition())))
                            strength = std::max(strength, effect * .1f);
                    } else if (auto simulation = car.GetNFS4Simulation()) {
                        auto const &state = simulation->state;
                        NFS4::WheelEffectInput input;
                        input.roadAlignment = state.collision.body.normalInBody.y;
                        input.airborne = state.road.landing.airborneTicks != 0;
                        input.frontSlip = state.handling.tires.frontSlip;
                        input.rearSlip = state.handling.tires.rearSlip;
                        input.slipRatio = state.handling.slipRatio;
                        float const effect = NFS4::WheelEffectStrength(input, wheel);
                        if (NFS4::SelectWheelMark(effect, state.preparedRoad.surface, state.preparedRoad.weather) ==
                            NFS4::WheelMarkType::Rubber)
                            strength = std::max(strength, effect);
                    } else {
                        auto const &info = car.GetVehicle()->getWheelInfo(wheel);
                        if (info.m_raycastInfo.m_isInContact && std::abs(car.GetSpeedKmHour()) > 5.f)
                            strength = std::max(strength, 1.f - float(info.m_skidInfo));
                    }
                }
                auto const offset = car.carBodyModel.position - activeCamera.position;
                float const distance = glm::length(offset);
                m_skidAudio->Update(index, strength, distance, distance > .001f ? glm::dot(offset, right) / distance : 0.f);
            }
        }
        if (!m_paused && m_nfs3EngineAudio) {
            glm::vec3 const right{activeCamera.viewMatrix[0][0], activeCamera.viewMatrix[1][0], activeCamera.viewMatrix[2][0]};
            std::size_t index = 0;
            for (auto const &racer : m_racerManager.racers) {
                if (racer == m_playerAgent) continue;
                auto const &car = *racer->vehicle;
                auto const state = ReadRaceTelemetry(car);
                auto const offset = car.carBodyModel.position - activeCamera.position;
                float const distance = glm::length(offset);
                int const rpm = state.rpm > 0 ? state.rpm : static_cast<int>(car.assetData.physicsData.engineMinimumRpm);
                m_nfs3EngineAudio->UpdateNearby(index++, rpm, state.redlineRpm, distance,
                    distance > .001f ? glm::dot(offset, right) / distance : 0.f);
            }
        }
        if (!m_paused && m_trackAudio) {
            if (m_trackAudio->Stats().failed) {
                LOG(WARNING) << "Track audio stopped after a playback error";
                m_trackAudio.reset();
            } else {
                auto const listener = NFS4::ListenerFromView(activeCamera.position, activeCamera.viewMatrix);
                auto const &position = listener.position;
                (void)NFS4::QueryRoad(*m_physicsManager.GetNFS4RoadScene(), {position[0], position[1], position[2]}, m_audioRoadContact);
                NFS4::TrackAmbienceView view{listener.position, listener.right, listener.forward};
                view.originalTrack = NFS4::OriginalTrackIndex(m_track->name);
                m_trackAudio->Update(m_audioRoadContact.block, view, static_cast<std::uint32_t>(m_ticks));
            }
        }

        m_orbitalManager.Update(activeCamera);

        if (m_inputManager.mouseLeft && m_inputManager.GetWindowStatus() == GAME) {
            std::optional targetedEntity{m_physicsManager.CheckForPicking(m_inputManager.cursorX, m_inputManager.cursorY,
                                                                          activeCamera.viewMatrix, activeCamera.projectionMatrix)};
            // Make the targeted entity 'sticky', else it vanishes after 1 frame
            if (targetedEntity.has_value()) {
                m_targetedEntity = targetedEntity;
            }
        }

        if (m_userParams.physicsDebugView) {
            m_physicsManager.GetDynamicsWorld()->debugDrawWorld();
        }

        std::optional<CameraTrackContact> cameraContact;
        if (m_activeCameraMode==FOLLOW_CAR) {
            auto const target=m_renderer.GetCameraTargetVehicleID();
            if (target<m_racerManager.racers.size()) {
                auto const *vehicle=m_racerManager.racers[target]->vehicle->GetNFS4Simulation();
                auto const *scene=m_physicsManager.GetNFS4RoadScene();
                if (vehicle && scene) cameraContact=CameraContactFromRoad(*scene,vehicle->state.preparedRoad.contact);
            }
        }
        m_assetChanged = m_renderer.Render(m_totalTime, deltaTime, activeCamera, m_hermiteCamera, m_orbitalManager.GetActiveGlobalLight(),
                                           m_userParams, m_loadedAssets, m_racerManager.racers, m_targetedEntity, &m_skidMarkSystem,
                                           m_racerManager.PlayerStanding(), m_originalStart ? &m_startSequence.Frame() : nullptr,
                                           cameraContact, m_fieldTiming ? m_fieldTiming->Field() : std::span<RaceFieldEntry const>{});

        if (!m_paused && m_rainSounds) {
            m_rainSounds->SetIntensity(m_renderer.RainIntensity());
            for (auto const &sound : m_renderer.WeatherSounds())
                (void)m_rainSounds->PlayImpact(sound.sample,sound.volume,static_cast<std::uint16_t>(sound.pan));
        }

        // Draw the Game UI
        if (!m_paused) m_uiManager.Update(m_inputManager);
        else {
            auto view = m_carCamera.View();
            auto const action = m_pauseMenu.Draw(m_userParams, view);
            if (view != m_carCamera.View()) m_carCamera.SetView(view);
            AudioOutput::SetEffectsVolume(Config::get().effectsVolume);
            if (m_music) m_music->SetVolume(float(Config::get().musicVolume));
            if (action == RacePauseMenu::Action::Continue) SetPaused(false);
            if (action == RacePauseMenu::Action::Restart) m_assetChanged = true;
            if (action == RacePauseMenu::Action::Quit) m_finished = true;
        }

        // Keep track of total elapsed time
        m_totalTime += deltaTime;
        if (!m_paused) ++m_ticks;
    }

    bool RaceSession::IsFinished() const {
        return m_finished;
    }

    bool RaceSession::AssetChanged() const {
        return m_assetChanged;
    }
} // namespace OpenNFS
