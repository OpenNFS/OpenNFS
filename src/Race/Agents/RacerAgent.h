#pragma once

#include "CarAgent.h"
#include "DriverPolicy.h"
#include <string>
#include <random>
#include <stdexcept>

namespace OpenNFS {
    struct RacerData {
        std::string name;
        std::string favouriteVehicle;
    };

    class RacerAgent final : public CarAgent {
      public:
        RacerAgent(RacerData const &racerData, std::shared_ptr<Car> const &car, std::shared_ptr<Track> const &raceTrack, uint32_t racerID = 0);
        void Simulate() override;
        RacerState State() const;
        void SetDriverPolicy(std::unique_ptr<DriverPolicy> policy);

        uint32_t m_futureVroadID = 0;
        glm::vec3 targetVroadPosition;

      private:
        void _Drive();

        // Configuration constants
        static constexpr uint32_t kBlockTickLimit{200};
        static constexpr uint32_t kStuckTicksThreshold{60}; // Ticks at low speed before considered stuck
        static constexpr uint32_t kReverseTicksLimit{60};   // How long to reverse when stuck
        static constexpr uint32_t kMaxReverseAttempts{4};   // Max reverse attempts before reset

        // AI state
        std::unique_ptr<DriverPolicy> m_driver{std::make_unique<TrackFollowingDriver>()};
        RacerState m_state = RacerState::TRACK_FOLLOWING;
        RacerState m_nextState = RacerState::TRACK_FOLLOWING;

        // Identity and tracking
        uint32_t m_racerID = 0;
        std::mt19937 m_resetRandom;
        uint32_t m_lastTrackBlockID = 0;

        // State counters
        uint32_t m_ticksInBlock = 0;                         // Ticks spent in current track block
        uint32_t m_ticksStuck = 0;                           // Consecutive ticks at low speed
        uint32_t m_ticksReversing = 0;                       // Ticks spent in STUCK_REVERSING state
        uint32_t m_reverseAttempts = 0;                      // Number of reverse attempts made
    };
} // namespace OpenNFS
