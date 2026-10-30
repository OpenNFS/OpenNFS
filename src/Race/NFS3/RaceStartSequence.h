#pragma once
#include "RaceStart.h"
#include <algorithm>
#include <cmath>

namespace OpenNFS::NFS3 {
    struct RaceStartFrame {
        int tick{};
        StartSignal signal{StartSignal::None};
        std::uint32_t colour{};
    };

    // Host clock for the recovered 64 Hz presentation. High Stakes 0051bbe0
    // uses the same single-race signal ticks and sound slots as NFS3 004c48d0.
    // Return time after GO for
    // backends without original pre-start updates. NFS3 instead advances its own
    // tick-zero simulation throughout this presentation.
    class RaceStartSequence {
      public:
        template <class Emit> float Advance(float seconds, Emit emit) {
            if (!std::isfinite(seconds) || seconds <= 0.f) return 0.f;
            constexpr double kStartSeconds = kRaceStartTick / 64.0;
            double const waiting = std::min(double(seconds), std::max(0.0, kStartSeconds - m_seconds));
            m_seconds = std::min(544.0 / 64.0, m_seconds + seconds);
            int const tick = static_cast<int>(m_seconds * 64.0);
            while (m_frame.tick < tick) {
                ++m_frame.tick;
                if (auto const event = StepRaceStart(m_state, m_frame.tick)) {
                    m_frame.signal = event->signal;
                    m_frame.colour = event->colour;
                    emit(*event);
                }
            }
            return static_cast<float>(double(seconds) - waiting);
        }
        [[nodiscard]] bool Waiting() const { return !m_state.running; }
        [[nodiscard]] RaceStartFrame const &Frame() const { return m_frame; }
      private:
        double m_seconds{};
        RaceStartState m_state;
        RaceStartFrame m_frame;
    };
}
