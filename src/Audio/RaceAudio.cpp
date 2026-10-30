#include "RaceAudio.h"
#include "NFS3/RaceMusic.h"
#include "NFS3/RainSound.h"
#include "NFS4/BankAssets.h"
#include "NFS4/CameraListener.h"
#include "NFS4/MusicSelection.h"
#include "NFS4/NearbyVoice.h"
#include "../Physics/NFS3/NFS3Simulation.h"
#include "../Race/NFS3/WheelEffects.h"
#include "../Race/NFS4/WheelEffects.h"
#include "../Race/RaceTelemetry.h"
#include <Shared/HRZ/TrackSky.h>
#include <bit>

namespace OpenNFS {
    RaceAudio::RaceAudio(std::shared_ptr<Track> const &track, std::shared_ptr<PlayerAgent> const &player,
                         RacerManager const &racers, PhysicsManager const &physics)
        : m_track(track), m_playerAgent(player), m_racerManager(racers), m_physicsManager(physics) {
        auto const &currentCar = player->vehicle;
        ApplyVolumes();
        if (Config::get().audio.effectsVolume > 0 &&
            (m_track->Assets().nfsVersion == NFSVersion::NFS_3 || m_track->Assets().nfsVersion == NFSVersion::NFS_4)) {
            try {
                auto const path = std::filesystem::path(m_track->Assets().basePath).parent_path().parent_path() /
                                  "audio/speech/english/cnteng.bnk";
                m_countdownSpeech = std::make_unique<OneShotBank>(LibOpenNFS::Shared::EaSoundBank(path));
                m_countdownOutput = std::make_unique<AudioOutput>(*m_countdownSpeech, OneShotBank::OutputRate);
            } catch (std::exception const &error) {
                m_countdownSpeech.reset();
                LOG(WARNING) << "Countdown speech unavailable: " << error.what();
            }
        }
        if (Config::get().audio.effectsVolume > 0 && (m_track->Assets().nfsVersion==NFSVersion::NFS_3 || m_track->Assets().nfsVersion==NFSVersion::NFS_4) && m_track->Assets().conditions.weather &&
            m_track->Assets().sky && m_track->Assets().sky->weather.type==LibOpenNFS::Shared::TrackPrecipitation::Rain) {
            try {
                auto const path=std::filesystem::path(m_track->Assets().basePath).parent_path().parent_path()/"audio/sfx/rain.bnk";
                m_rainSounds=std::make_unique<NFS3::RainPlayback>(LibOpenNFS::Shared::EaSoundBank(path),
                    m_track->Assets().nfsVersion==NFSVersion::NFS_4 ? RainGame::HighStakes : RainGame::NFS3);
                m_rainOutput=std::make_unique<AudioOutput>(*m_rainSounds,NFS3::RainPlayback::OutputRate);
            } catch (std::exception const &error) {
                m_rainSounds.reset();
                LOG(WARNING)<<"Rain impacts unavailable: "<<error.what();
            }
        }
        if (Config::get().audio.effectsVolume > 0 && currentCar->GetNFS4Simulation() && m_track->Assets().nfsVersion==NFSVersion::NFS_4) {
            try {
                auto const carDirectory=std::filesystem::path(CAR_PATH)/"NFS_4"/currentCar->assetPath;
                auto const fallback=std::filesystem::path(m_track->Assets().basePath).parent_path().parent_path()/"audio"/"sfx";
                std::vector<std::filesystem::path> racerDirectories;
                for (auto const &racer : m_racerManager.racers)
                    racerDirectories.push_back(std::filesystem::path(CAR_PATH)/"NFS_4"/racer->vehicle->assetPath);
                m_engineAudio=std::make_unique<NFS4::EnginePlayback>(carDirectory,fallback,racerDirectories);
                m_nearbyAudioCandidates.reserve(m_racerManager.racers.size());
                LOG(INFO)<<"Started car-specific engine audio from "<<carDirectory.string();
            } catch (std::exception const &error) { LOG(WARNING)<<"Engine audio unavailable: "<<error.what(); }
        }
        if (Config::get().audio.effectsVolume > 0 && currentCar->assetData.tag == NFSVersion::NFS_3) {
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
                UpdatePlayerEngineAudio();
                m_nfs3EngineOutput = std::make_unique<AudioOutput>(*m_nfs3EngineAudio, NFS3::EnginePlayback::OutputRate);
                LOG(INFO) << "Started NFS3 player engine audio from " << bank.string();
            } catch (std::exception const &error) {
                m_nfs3EngineAudio.reset();
                LOG(WARNING) << "NFS3 engine audio unavailable: " << error.what();
            }
        }
        if (Config::get().audio.effectsVolume > 0 && m_track->Assets().nfsVersion == NFSVersion::NFS_4 && m_physicsManager.GetNFS4RoadScene()) {
            try {
                auto scene = NFS4::TrackAudioFromAssets(m_track->Assets());
                auto const directory = std::filesystem::path(m_track->Assets().basePath).parent_path().parent_path() / "audio" / "sfx";
                auto const bank = directory / NFS4::TrackSoundBankName(scene.originalTrack, m_track->Assets().conditions.night, m_track->Assets().conditions.weather);
                m_trackAudio = std::make_unique<NFS4::TrackPlayback>(std::move(scene), bank);
                LOG(INFO) << "Started static track audio from " << bank.string();
            } catch (std::exception const &error) { LOG(WARNING) << "Track audio unavailable: " << error.what(); }
        }
        if (Config::get().audio.effectsVolume > 0) {
            auto const directory = std::filesystem::path(RESOURCE_PATH) /
                                   (m_track->Assets().nfsVersion == NFSVersion::NFS_4 ? "NFS_4/data/audio/sfx" : "NFS_3/gamedata/audio/sfx");
            try {
                m_skidAudio = std::make_unique<SkidPlayback>(directory / "gen.bnk", m_racerManager.racers.size());
                m_skidOutput = std::make_unique<AudioOutput>(*m_skidAudio, SkidPlayback::OutputRate);
            } catch (std::exception const &error) {
                LOG(WARNING) << "Skid audio unavailable: " << error.what();
            }
        }
        if (Config::get().audio.musicVolume > 0) {
            try {
                StreamingMusic::Selection selectNext;
                if (m_track->Assets().nfsVersion==NFSVersion::NFS_4) {
                    auto const directory=std::filesystem::path(m_track->Assets().basePath).parent_path().parent_path()/"audio"/"music";
                    if (std::filesystem::is_directory(directory))
                        selectNext=[directory,random=NFS4::MusicRandom{}]() mutable {
                            return directory/("game"+std::to_string(NFS4::SelectRaceSong(random.Next()))+".asf");
                        };
                }
                if (m_track->Assets().nfsVersion == NFSVersion::NFS_3) {
                    auto const directory = std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/audio/pc";
                    auto const song = NFS3::RaceMusicPath(directory, m_track->Assets().tag, Config::get().race.opponents.seed);
                    m_musicIntensity = std::make_shared<std::atomic<unsigned>>(0);
                    m_music = std::make_unique<StreamingMusic>(NFS3::RaceMusicSelection(song, m_musicIntensity),
                        static_cast<float>(Config::get().audio.musicVolume));
                    LOG(INFO) << "Started NFS3 dynamic race music: " << song.string();
                }
                if (selectNext) {
                    m_music=std::make_unique<StreamingMusic>(std::move(selectNext),static_cast<float>(Config::get().audio.musicVolume));
                    LOG(INFO) << "Started original race music";
                }
            } catch (std::exception const &error) { LOG(WARNING) << "Music unavailable: " << error.what(); }
        }
    }

    RaceAudio::~RaceAudio() {
        AudioOutput::SetEffectsPaused(false);
        if (m_music) LOG(INFO) << "Race music: " << m_music->PlayedFrames() << " audio frames consumed";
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

    void RaceAudio::UpdatePlayerEngineAudio() {
        if (!m_nfs3EngineAudio) return;
        auto const &car = *m_playerAgent->vehicle;
        auto const state = ReadRaceTelemetry(car);
        // Bullet has not stepped during the opening camera animation. The
        // engine should already idle while the grid is waiting to start.
        int const rpm = state.rpm > 0 ? state.rpm : static_cast<int>(car.assetData.physicsData.engineMinimumRpm);
        m_nfs3EngineAudio->Update(rpm, state.redlineRpm,
            static_cast<std::uint8_t>(std::clamp(state.throttle, 0.f, 1.f) * 255.f), state.airborneTicks);
    }

    void RaceAudio::UpdateEngineAudio(NFS4::SimulationContext const &context, BaseCamera const &camera, CameraMode cameraMode, unsigned cameraTarget) {
        // Physics integrates at 64 Hz; audio controls and handling advance at 32 Hz.
        if (!m_engineAudio || (context.tick & 1u)) return;
        auto const *vehicle=m_playerAgent->vehicle->GetNFS4Simulation();
        auto const &parameters=vehicle->parameters.handling.vehicle.powertrain;
        try {
            NFS4::EngineAudioInput input{vehicle->state.handling.powertrain.rpm, parameters.idleRPM,
                                        parameters.gears.redlineRPM, vehicle->command.throttle};
            auto const listener = NFS4::ListenerFromView(camera.position, camera.viewMatrix);
            auto const &body = vehicle->state.collision.body;
            NFS4::AudioVector const source{body.position.x, body.position.y, body.position.z};
            NFS4::AudioVector const sourceVelocity{body.velocity.x, body.velocity.y, body.velocity.z};
            NFS4::AudioVector const sourceForward{body.basis[6], body.basis[7], body.basis[8]};
            NFS4::AudioVector listenerVelocity{};
            if (cameraMode == FOLLOW_CAR) {
                auto const target = m_racerManager.racers.at(cameraTarget)->vehicle;
                if (auto const *followed = target->GetNFS4Simulation()) {
                    auto const &velocity = followed->state.collision.body.velocity;
                    listenerVelocity = {velocity.x, velocity.y, velocity.z};
                }
            } else if (m_hasAudioCameraPosition && m_previousAudioCameraMode == cameraMode) {
                // Original 00427320 uses 32 times the listener delta.
                listenerVelocity = NFS4::OriginalAudioVector((camera.position - m_previousAudioCameraPosition) * 32.f);
            }
            m_previousAudioCameraPosition = camera.position;
            m_previousAudioCameraMode = cameraMode;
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

    void RaceAudio::UpdateMusic() {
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
    }
    void RaceAudio::UpdateListener(BaseCamera const &activeCamera, std::uint64_t ticks) {
        if (m_skidAudio) {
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
        if (m_nfs3EngineAudio) {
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
        if (m_trackAudio) {
            if (m_trackAudio->Stats().failed) {
                LOG(WARNING) << "Track audio stopped after a playback error";
                m_trackAudio.reset();
            } else {
                auto const listener = NFS4::ListenerFromView(activeCamera.position, activeCamera.viewMatrix);
                auto const &position = listener.position;
                (void)NFS4::QueryRoad(*m_physicsManager.GetNFS4RoadScene(), {position[0], position[1], position[2]}, m_audioRoadContact);
                NFS4::TrackAmbienceView view{listener.position, listener.right, listener.forward};
                view.originalTrack = NFS4::OriginalTrackIndex(m_track->Assets().name);
                m_trackAudio->Update(m_audioRoadContact.block, view, static_cast<std::uint32_t>(ticks));
            }
        }
    }
    void RaceAudio::UpdateWeather(unsigned intensity, std::span<WeatherEffects::RainDropSound const> sounds) {
        if (!m_rainSounds) return;
        m_rainSounds->SetIntensity(intensity);
        for (auto const &sound : sounds)
            (void)m_rainSounds->PlayImpact(sound.sample, sound.volume, static_cast<std::uint16_t>(sound.pan));
    }
    void RaceAudio::PlayCountdown(unsigned sound) {
        if (m_countdownSpeech && !m_countdownSpeech->Play(sound)) LOG(WARNING) << "Countdown speech request dropped";
    }
    void RaceAudio::SetPaused(bool paused) { AudioOutput::SetEffectsPaused(paused); }
    void RaceAudio::ApplyVolumes() {
        AudioOutput::SetEffectsVolume(Config::get().audio.effectsVolume);
        if (m_music) m_music->SetVolume(float(Config::get().audio.musicVolume));
    }
}
