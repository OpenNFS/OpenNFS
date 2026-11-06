#include "RacerAgent.h"

#include "../../Physics/Car.h"
#include "../../Physics/NFS3/NFS3Simulation.h"

namespace OpenNFS {
    RacerAgent::RacerAgent(RacerData const &racerData, std::shared_ptr<Car> const &car, std::shared_ptr<Track> const &raceTrack,
                           uint32_t racerID)
        : CarAgent(AgentType::AI, car, raceTrack), m_racerID(racerID), m_resetRandom(Config::get().race.opponents.seed + racerID) {
        name = racerData.name;
        this->vehicle = std::make_shared<Car>(car->assetData, car->assetPath);
        vehicle->physicsModel = Config::get().race.physicsModel;
    }

    void RacerAgent::SetDriverPolicy(std::unique_ptr<DriverPolicy> policy) {
        if (!policy)
            throw std::invalid_argument("Driver policy must not be null");
        if (vehicle->Model() == PhysicsModel::NFS4_PC)
            throw std::invalid_argument("Use the High Stakes race decision policy for original HS handling");
        m_driver = std::move(policy);
    }

    void RacerAgent::Simulate(float seconds) {
        // Update data required for track physics update
        this->_UpdateRoadLocation();

        // Original NFS4 decisions and handling run at simulation priorities,
        // independently of rendering frequency and this legacy controller.
        if (vehicle->physicsModel == PhysicsModel::NFS4_PC)
            return;

        // Countdown time must not count as a stuck car. Keep policy ownership
        // outside the physics model so the original AI can replace this follower.
        if (auto const *simulation = vehicle->GetNFS3Simulation(); simulation && !simulation->RaceRunning())
            return;

        auto const &transform = vehicle->GetVehicleRigidBody()->getWorldTransform();
        auto const previous = m_recovery.State();
        if (previous == RacerState::RESETTING) {
            auto resetRow = m_nearestVroadID;
            // Repeated failed reversals can mean an obstruction at the road
            // centre itself. Move the final recovery beyond that obstruction
            // instead of repeatedly respawning inside it.
            auto const &road = m_track->Assets().virtualRoad;
            constexpr float RecoveryDistance = 8.f;
            float distance = 0;
            if (m_recovery.Attempts() >= 3 && !road.empty()) {
                for (unsigned step = 1; step < road.size() && distance < RecoveryDistance; ++step) {
                    unsigned const next = (resetRow + 1) % static_cast<unsigned>(road.size());
                    distance += glm::distance(road[resetRow].position, road[next].position);
                    resetRow = next;
                }
            }
            ResetToVroad(resetRow, static_cast<float>(m_resetRandom() / double(std::mt19937::max()) - .5));
            m_recovery.Reset(Utils::bulletToGlm(vehicle->GetVehicleRigidBody()->getWorldTransform().getOrigin()));
        } else {
            m_recovery.Update(Utils::bulletToGlm(transform.getOrigin()), vehicle->GetSpeedKmHour(), transform.getBasis().getColumn(1).y(),
                              seconds);
        }
        if (previous != m_recovery.State())
            LOG(DEBUG) << "Racer " << m_racerID << " recovery: " << magic_enum::enum_name(m_recovery.State());
        _Drive();
    }

    RacerState RacerAgent::State() const {
        return m_recovery.State();
    }

    void RacerAgent::_Drive() {
        DriverObservation observation;
        observation.state = m_recovery.State();
        observation.maximumSteer = vehicle->assetData.physicsData.steeringClamp;
        auto const *wheels = vehicle->GetVehicle();
        if (wheels->getNumWheels() >= 4)
            observation.wheelbase = std::max(1.f, std::abs(wheels->getWheelInfo(0).m_chassisConnectionPointCS.z() -
                                                           wheels->getWheelInfo(2).m_chassisConnectionPointCS.z()));
        observation.speedKmh = vehicle->GetSpeedKmHour();
        observation.maximumSpeedKmh = vehicle->assetData.physicsData.maxSpeed;
        observation.roadRow = m_nearestVroadID;
        observation.reverseAttempts = m_recovery.Attempts();
        observation.position = Utils::bulletToGlm(vehicle->GetVehicleRigidBody()->getWorldTransform().getOrigin());
        observation.forward = Utils::bulletToGlm(vehicle->GetVehicle()->getForwardVector());
        observation.road = m_track->Assets().virtualRoad;
        std::copy_n(vehicle->rangefinderInfo.rangefinders, observation.clearance.size(), observation.clearance.begin());
        observation.explicitReverseGear = vehicle->Model() == PhysicsModel::NFS3_PC;
        observation.currentGear = vehicle->vehicleState.requestedGear;
        auto const decision = m_driver->Decide(observation);
        if (!decision.apply)
            return;
        if (m_recovery.State() == RacerState::TRACK_FOLLOWING) {
            m_futureVroadID = decision.targetRow;
            targetVroadPosition = decision.targetPosition;
        }
        vehicle->ApplyControls(decision.controls);
    }
} // namespace OpenNFS
