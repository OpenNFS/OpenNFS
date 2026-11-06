#pragma once
#include "DriverPolicy.h"

namespace OpenNFS {
    // Recover only after sustained lack of movement. Road-block boundaries,
    // bridge crossings and rendering frequency do not affect these timers.
    class RecoveryController {
      public:
        void Update(glm::vec3 position, float speedKmh, float upright, float seconds) {
            constexpr float OverturnedSeconds = 2.f, ReverseSeconds = 1.8f, StationarySeconds = 3.f;
            constexpr float ProgressDistance = 2.f, RecoveryClearance = 12.f, StationarySpeedKmh = 5.f;
            constexpr unsigned MaximumReverseAttempts = 3;
            if (m_state == RacerState::RESETTING)
                return;
            float const dt = std::clamp(seconds, 0.f, .25f);
            if (!m_initialized)
                Reset(position);
            m_overturned = upright < .15f ? m_overturned + dt : 0;
            if (m_overturned >= OverturnedSeconds) {
                m_state = RacerState::RESETTING;
                return;
            }
            if (m_state == RacerState::STUCK_REVERSING) {
                m_reversing += dt;
                if (m_reversing >= ReverseSeconds) {
                    m_state = RacerState::TRACK_FOLLOWING;
                    m_stationary = 0;
                    m_anchor = position;
                }
                return;
            }
            if (glm::distance(position, m_anchor) >= ProgressDistance) {
                m_anchor = position;
                m_stationary = 0;
            } else if (std::abs(speedKmh) < StationarySpeedKmh)
                m_stationary += dt;
            else
                m_stationary = 0;
            if (glm::distance(position, m_lastRecovery) >= RecoveryClearance)
                m_attempts = 0;
            if (m_stationary >= StationarySeconds) {
                m_state = m_attempts >= MaximumReverseAttempts ? RacerState::RESETTING : RacerState::STUCK_REVERSING;
                ++m_attempts;
                m_reversing = 0;
                m_lastRecovery = position;
            }
        }
        void Reset(glm::vec3 position) {
            m_state = RacerState::TRACK_FOLLOWING;
            m_anchor = m_lastRecovery = position;
            m_stationary = m_reversing = m_overturned = 0;
            m_attempts = 0;
            m_initialized = true;
        }
        [[nodiscard]] RacerState State() const {
            return m_state;
        }
        [[nodiscard]] unsigned Attempts() const {
            return m_attempts;
        }

      private:
        RacerState m_state{RacerState::TRACK_FOLLOWING};
        glm::vec3 m_anchor{}, m_lastRecovery{};
        float m_stationary{}, m_reversing{}, m_overturned{};
        unsigned m_attempts{};
        bool m_initialized{};
    };
} // namespace OpenNFS
