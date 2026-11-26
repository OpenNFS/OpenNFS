#include "RaceCameras.h"
#include "CameraBlend.h"

namespace OpenNFS {
    RaceCameras::RaceCameras(InputManager const &input, Track const &track)
        : m_inputManager(input), m_freeCamera(input, track.Assets().trackBlocks[0].position),
          m_hermiteCamera(track.centerSpline, input), m_carCamera(input), m_canCamera(input), m_finishCamera(input) {
        if (track.Assets().nfsVersion == NFSVersion::NFS_3 || track.Assets().nfsVersion == NFSVersion::NFS_4)
            m_canCamera.Load(track.Assets().cameraAnimation, track.Assets().cameraAnimationTicksPerFrame);
        m_finishCamera.Load(track.Assets().finishCameraAnimation, track.Assets().finishCameraAnimationTicksPerFrame);
    }

    void RaceCameras::Update(float deltaTime, float totalTime, std::shared_ptr<Car> const &player,
                             std::shared_ptr<Car> const &target, NFS3::RaceStartFrame const *intro) {
        if (m_finishing) {
            // The crossing was detected during this frame's simulation. Start
            // at frame zero instead of charging that earlier time to the clip.
            if (m_finishJustStarted) m_finishJustStarted = false;
            else m_finishSeconds += std::max(0.f, deltaTime);
            auto const origin = player->GetVehicleRigidBody()->getWorldTransform().getOrigin();
            if (m_finishCamera.Available())
                m_finishCamera.Sample(static_cast<unsigned>(m_finishSeconds * 64), false,
                                      {origin.x(), origin.y(), origin.z()}, true);
            else m_carCamera.FollowCar(player, deltaTime, false);
            return;
        }
        if (intro != nullptr) {
            m_canCamera.interiorVehicle = nullptr;
            m_carCamera.FollowCar(player, deltaTime, false);
            if (m_canCamera.Available()) {
                constexpr unsigned BlendTicks = 48; // Three quarters of a second at 64 Hz.
                unsigned const tick = intro->tick;
                unsigned const blendStart = std::min(m_canCamera.EndTick(), unsigned(NFS3::kRaceStartTick) - BlendTicks);
                auto const origin = player->GetVehicleRigidBody()->getWorldTransform().getOrigin();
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
                m_carCamera.FollowCar(target, deltaTime);
                break;
            case HERMITE_FLYTHROUGH:
                m_hermiteCamera.UseSpline(totalTime);
                break;
            case CAN_FLYTHROUGH: {
                m_canCamera.interiorVehicle = nullptr;
                auto const car = target;
                auto const origin = car->GetVehicleRigidBody()->getWorldTransform().getOrigin();
                m_canCamera.Sample(static_cast<unsigned>(totalTime * 64.f), true,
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

    BaseCamera &RaceCameras::Active(ParamData const &parameters, bool intro) {
        if (m_finishing) {
            m_activeCameraMode = m_finishCamera.Available() ? CAN_FLYTHROUGH : FOLLOW_CAR;
            return m_finishCamera.Available() ? static_cast<BaseCamera &>(m_finishCamera) : static_cast<BaseCamera &>(m_carCamera);
        }
        if (intro) {
            m_activeCameraMode = m_canCamera.Available() ? CAN_FLYTHROUGH : FOLLOW_CAR;
            return m_canCamera.Available() ? static_cast<BaseCamera &>(m_canCamera) : static_cast<BaseCamera &>(m_carCamera);
        }
        if (parameters.attachCamToHermite) {
            if (m_canCamera.Available()) {
                m_activeCameraMode = CAN_FLYTHROUGH;
                return m_canCamera;
            }
            m_activeCameraMode = HERMITE_FLYTHROUGH;
            return m_hermiteCamera;
        }
        if (parameters.attachCamToCar) {
            m_activeCameraMode = FOLLOW_CAR;
            return m_carCamera;
        }
        m_activeCameraMode = FREE_LOOK;
        return m_freeCamera;
    }

}
