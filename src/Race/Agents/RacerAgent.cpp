#include "RacerAgent.h"
#include "RecoveryPolicy.h"

#include "../../Physics/Car.h"
#include "../../Physics/NFS3/NFS3Simulation.h"
#include "lib/glm/glm/gtx/vector_angle.hpp"

namespace OpenNFS {
    RacerAgent::RacerAgent(RacerData const &racerData, std::shared_ptr<Car> const &car, std::shared_ptr<Track> const &raceTrack, uint32_t racerID)
        : CarAgent(AgentType::AI, car, raceTrack), m_racerID(racerID), m_resetRandom(Config::get().race.opponents.seed + racerID) {
        name = racerData.name;
        this->vehicle = std::make_shared<Car>(car->assetData, car->assetPath);
        vehicle->physicsModel = Config::get().race.physicsModel;
        if (vehicle->physicsModel == PhysicsModel::BULLET) vehicle->assetData.physicsData.maxSpeed = 100.f;
    }

    void RacerAgent::SetDriverPolicy(std::unique_ptr<DriverPolicy> policy) {
        if (!policy) throw std::invalid_argument("Driver policy must not be null");
        if (vehicle->Model() == PhysicsModel::NFS4_PC)
            throw std::invalid_argument("Use the High Stakes race decision policy for original HS handling");
        m_driver = std::move(policy);
    }

    void RacerAgent::Simulate() {
        // Update data required for track physics update
        this->_UpdateRoadLocation();

        // Original NFS4 decisions and handling run at simulation priorities,
        // independently of rendering frequency and this legacy controller.
        if (vehicle->physicsModel == PhysicsModel::NFS4_PC) return;

        // Countdown time must not count as a stuck car. Keep policy ownership
        // outside the physics model so the original AI can replace this follower.
        if (auto const *simulation = vehicle->GetNFS3Simulation(); simulation && !simulation->RaceRunning()) return;

        // FSM: State transitions and logic
        switch (m_state) {
        case RacerState::RESETTING:
            // Reset position and state
            ResetToVroad(m_nearestVroadID, static_cast<float>(m_resetRandom() / double(std::mt19937::max()) - .5));
            m_nextState = RacerState::TRACK_FOLLOWING;
            m_ticksInBlock = 0;
            m_lastTrackBlockID = m_nearestTrackblockID;
            m_ticksStuck = 0;
            m_ticksReversing = 0;
            m_reverseAttempts = 0;
            break;
        case RacerState::TRACK_FOLLOWING: {
            bool const goingBackwards = MovedBackwardsOnLoop(m_lastTrackBlockID, m_nearestTrackblockID,
                static_cast<uint32_t>(m_track->Assets().trackBlocks.size()));
            bool const noProgress{m_ticksInBlock > kBlockTickLimit};
            bool const upsideDown{vehicle->rangefinderInfo.upDistance <= 0.1f && vehicle->rangefinderInfo.downDistance > 1.f};
            if (noProgress) ++m_ticksStuck;
            switch (ChooseRecovery(upsideDown || goingBackwards, noProgress, m_ticksStuck,
                                   m_reverseAttempts, kStuckTicksThreshold, kMaxReverseAttempts)) {
            case RecoveryAction::Reset:
                m_nextState = RacerState::RESETTING;
                break;
            case RecoveryAction::Reverse:
                m_nextState = RacerState::STUCK_REVERSING;
                m_ticksReversing = 0;
                ++m_reverseAttempts;
                break;
            case RecoveryAction::Follow:
                if (!noProgress) {
                    m_ticksStuck = 0;
                    m_reverseAttempts = 0;
                }
                break;
            }
        } break;
        case RacerState::STUCK_REVERSING:
            ++m_ticksReversing;

            // Check if we've reversed long enough
            if (m_ticksReversing >= kReverseTicksLimit) {
                m_nextState = RacerState::TRACK_FOLLOWING;
                m_ticksReversing = 0;
                m_ticksStuck = 0; // Give forward motion a fresh chance
            }
            break;
        }

        _Drive();

        // Track progress through track blocks
        if (m_lastTrackBlockID != m_nearestTrackblockID) {
            m_lastTrackBlockID = m_nearestTrackblockID;
            m_ticksInBlock = 0;
        } else {
            ++m_ticksInBlock;
        }

        if (m_nextState != m_state) {
            LOG(DEBUG) << "Racer ID: " << m_racerID << " State Update: [" << magic_enum::enum_name(m_state) << "] -> ["
                       << magic_enum::enum_name(m_nextState) << "]";
            m_state = m_nextState;
        }
    }

    RacerState RacerAgent::State() const {
        return m_state;
    }

    void RacerAgent::_Drive() {
        DriverObservation observation;
        observation.state = m_state;
        observation.speedKmh = vehicle->GetSpeedKmHour();
        observation.maximumSpeedKmh = vehicle->assetData.physicsData.maxSpeed;
        observation.roadRow = m_nearestVroadID;
        observation.reverseAttempts = m_reverseAttempts;
        observation.position = vehicle->carBodyModel.position;
        observation.forward = Utils::bulletToGlm(vehicle->GetVehicle()->getForwardVector());
        observation.road = m_track->Assets().virtualRoad;
        std::copy_n(vehicle->rangefinderInfo.rangefinders, observation.clearance.size(), observation.clearance.begin());
        observation.explicitReverseGear = vehicle->Model() == PhysicsModel::NFS3_PC;
        observation.currentGear = vehicle->vehicleState.requestedGear;
        auto const decision = m_driver->Decide(observation);
        if (!decision.apply) return;
        if (m_state == RacerState::TRACK_FOLLOWING) {
            m_futureVroadID = decision.targetRow;
            targetVroadPosition = decision.targetPosition;
        }
        vehicle->ApplyControls(decision.controls);
    }
} // namespace OpenNFS
