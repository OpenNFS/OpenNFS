#include "PlayerAgent.h"

#include "../../Physics/Car.h"

namespace OpenNFS {
    PlayerAgent::PlayerAgent(InputManager const &inputManager, std::shared_ptr<Car> const &car, std::shared_ptr<Track> const &raceTrack)
        : CarAgent(PLAYER, car, raceTrack), m_inputManager(inputManager) {
        name = "DumbPanda";
        car->physicsModel = Config::get().nfs3Physics ? PhysicsModel::NFS3_PC :
            Config::get().hsPhysics ? PhysicsModel::NFS4_PC : PhysicsModel::BULLET;
    }

    void PlayerAgent::Simulate() {
        // Update data required for efficient track physics update
        this->_UpdateNearestTrackblock();
        this->_UpdateNearestVroad();

        vehicle->ApplyAccelerationForce(m_inputManager.accelerate, m_inputManager.reverse);
        vehicle->ApplyBrakingForce(m_inputManager.brakes);
        vehicle->ApplySteeringRight(m_inputManager.right);
        vehicle->ApplySteeringLeft(m_inputManager.left);
        vehicle->ApplyHandbrakes(m_inputManager.handbrakes);
        vehicle->ApplyGearChange(m_inputManager.shiftUp, m_inputManager.shiftDown);

        if (m_inputManager.reset) {
            ResetToVroad(m_nearestVroadID, 0.f);
        }

        if (m_inputManager.lights) {
            vehicle->ToggleHeadlights();
        }
    }
} // namespace OpenNFS
