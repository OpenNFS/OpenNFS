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
      private:
        InputManager const &m_inputManager;
        FreeCamera m_freeCamera;
        HermiteCamera m_hermiteCamera;
        CarCamera m_carCamera;
        NFS3::CanCamera m_canCamera;
        CameraMode m_activeCameraMode{FREE_LOOK};
    };
}
