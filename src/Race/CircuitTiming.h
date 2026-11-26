#pragma once
#include "RaceStanding.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <span>
#include <stdexcept>
#include <vector>

namespace OpenNFS {
    // Circuit rules for backends without their own race statistics. Positions
    // are distances along the road, not world-space proximity to the finish.
    class CircuitTiming {
      public:
        CircuitTiming(double length, int laps) : m_length(length), m_laps(laps) {
            if (length <= 0 || laps < 1) throw std::invalid_argument("Invalid circuit timing configuration");
        }
        void Update(double seconds, std::span<double const> distances) {
            if (m_racers.empty()) {
                m_racers.resize(distances.size());
                for (std::size_t i = 0; i < distances.size(); ++i) {
                    auto &racer = m_racers[i];
                    racer.previous = distances[i];
                    racer.started = distances[i] < m_length * .25;
                    racer.progress = racer.started ? distances[i] : distances[i] - m_length;
                }
            }
            if (distances.size() != m_racers.size()) throw std::logic_error("Race field changed during timing");
            double const step = std::max(0., seconds - m_seconds);
            m_seconds = seconds;
            for (std::size_t i = 0; i < distances.size(); ++i) {
                auto &racer = m_racers[i];
                double delta = distances[i] - racer.previous;
                delta -= std::round(delta / m_length) * m_length;
                bool const crossing = delta > 0 && racer.previous > m_length * .75 && distances[i] < m_length * .25;
                racer.previous = distances[i];
                if (racer.laps.size() == std::size_t(m_laps)) continue;
                // Resets cannot award the skipped part of a circuit.
                if (std::abs(delta) > std::max(30., step * 150.)) continue;
                racer.progress += delta;
                racer.travelled += delta;
                if (crossing) {
                    if (!racer.started) {
                        racer.started = true;
                        racer.travelled = distances[i];
                    } else if (racer.travelled >= m_length * .9) {
                        racer.laps.push_back(Ticks(seconds) - racer.lapStart);
                        racer.lapStart = Ticks(seconds);
                        racer.travelled = distances[i];
                        if (racer.laps.size() == std::size_t(m_laps)) racer.finish = Ticks(seconds);
                    }
                }
            }
            std::vector<std::size_t> order(m_racers.size());
            std::iota(order.begin(), order.end(), 0);
            std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) {
                auto const &first = m_racers[a], &second = m_racers[b];
                if (first.finish && second.finish) return first.finish < second.finish;
                if (bool(first.finish) != bool(second.finish)) return bool(first.finish);
                return first.progress > second.progress;
            });
            for (std::size_t i = 0; i < order.size(); ++i) m_racers[order[i]].position = int(i + 1);
        }
        RaceStanding Standing(std::size_t index) const {
            auto const &racer = m_racers.at(index);
            RaceStanding result;
            result.lapCount = m_laps;
            result.lap = std::min(int(racer.laps.size()) + 1, m_laps);
            result.position = racer.position;
            result.fieldSize = int(m_racers.size());
            result.finished = racer.finish != 0;
            result.elapsedTicks = racer.finish ? racer.finish : Ticks(m_seconds);
            result.currentLapTicks = Ticks(m_seconds) - racer.lapStart;
            if (!racer.laps.empty()) {
                result.lastLapTicks = racer.laps.back();
                result.bestLapTicks = *std::min_element(racer.laps.begin(), racer.laps.end());
                if (result.finished) result.currentLapTicks = *result.lastLapTicks;
            }
            return result;
        }
        std::vector<int> const &LapTicks(std::size_t index) const { return m_racers.at(index).laps; }
      private:
        static int Ticks(double seconds) { return int(std::lround(seconds * 64.)); }
        struct Racer {
            double previous{}, travelled{}, progress{};
            bool started{};
            int lapStart{}, finish{}, position{};
            std::vector<int> laps;
        };
        double m_length{}, m_seconds{};
        int m_laps{};
        std::vector<Racer> m_racers;
    };
}
