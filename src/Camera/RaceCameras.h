#pragma once
#include "CarCamera.h"
#include "FreeCamera.h"
#include "HermiteCamera.h"
#include "NFS3/CanCamera.h"
#include "../Race/NFS3/RaceStartSequence.h"
#include "../Scene/Track.h"

namespace OpenNFS {
    // Camera selection and CAN-to-driving blend; no physics or race ownership.
    class RaceCameras {
      public:
        RaceCameras(InputManager const &input, Track const &track);
        BaseCamera &Active(ParamData const &parameters, bool intro);
        void Update(float deltaTime, float totalTime, std::shared_ptr<Car> const &player,
                    std::shared_ptr<Car> const &target, NFS3::RaceStartFrame const *intro);
        CameraMode Mode() const { return m_activeCameraMode; }
        CarCamera &Driving() { return m_carCamera; }
        HermiteCamera &Spline() { return m_hermiteCamera; }
        void BeginFinish() { m_finishing = m_finishJustStarted = true; m_finishSeconds = 0; }
        bool FinishComplete() const {
            return m_finishing && m_finishSeconds >= (m_finishCamera.Available() ? m_finishCamera.EndTick() / 64.0 : 3.0);
        }
      private:
        InputManager const &m_inputManager;
        FreeCamera m_freeCamera;
        HermiteCamera m_hermiteCamera;
        CarCamera m_carCamera;
        NFS3::CanCamera m_canCamera;
        NFS3::CanCamera m_finishCamera;
        bool m_finishing{};
        bool m_finishJustStarted{};
        double m_finishSeconds{};
        CameraMode m_activeCameraMode{FREE_LOOK};
    };
}
