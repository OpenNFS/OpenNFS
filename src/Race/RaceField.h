#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace OpenNFS {
    struct RaceFieldEntry {
        std::string name;
        unsigned position{};
        bool player{};
        // Negative means ahead of the player. Empty until both cars have
        // crossed a common timing point; never fabricate a speed-based gap.
        std::optional<double> gapSeconds;
        std::array<float, 3> colour{1.f, 1.f, 1.f};
    };

    // Presentation timing, independent of the driving model and race rules.
    // Race completion, penalties and official results remain owned by rules.
    class RaceFieldTiming {
      public:
        explicit RaceFieldTiming(double circuitLength) : m_length(circuitLength) {
        }
        void Update(double seconds, std::span<double const> distances, std::span<std::string const> names,
                    std::span<std::array<float, 3> const> colours = {}) {
            if (m_length <= 0 || distances.empty())
                return;
            if (m_racers.size() != distances.size()) {
                m_racers.assign(distances.size(), {});
                for (std::size_t i = 0; i < distances.size(); ++i) {
                    auto &racer = m_racers[i];
                    racer.previous = distances[i];
                    racer.progress = WrappedDelta(distances[i] - distances.front());
                    racer.highWater = racer.progress;
                    racer.samples.push_back({racer.progress, seconds});
                }
                m_previousSeconds = seconds;
            }
            double const elapsed = std::max(0., seconds - m_previousSeconds);
            m_previousSeconds = seconds;
            for (std::size_t i = 0; i < distances.size(); ++i) {
                auto &racer = m_racers[i];
                double const delta = WrappedDelta(distances[i] - racer.previous);
                racer.previous = distances[i];
                // Discontinuous resets invalidate timing history. They do not
                // count as a lap or a fast traversal of the skipped section.
                if (std::abs(delta) > std::max(30., elapsed * 150.)) {
                    racer.samples.clear();
                    racer.progress += delta;
                    racer.highWater = racer.progress;
                } else
                    racer.progress += delta;
                if (racer.progress > racer.highWater + .25 || racer.samples.empty()) {
                    racer.highWater = racer.progress;
                    racer.samples.push_back({racer.progress, seconds});
                }
                while (racer.samples.size() > 2 && racer.samples.front().distance < racer.highWater - m_length * 2)
                    racer.samples.pop_front();
            }
            std::vector<unsigned> order(distances.size());
            std::iota(order.begin(), order.end(), 0);
            std::stable_sort(order.begin(), order.end(),
                             [&](unsigned a, unsigned b) { return m_racers[a].progress > m_racers[b].progress; });
            m_field.clear();
            auto const &player = m_racers.front();
            for (unsigned index : order) {
                auto const &racer = m_racers[index];
                RaceFieldEntry entry{index < names.size() ? names[index] : "Racer", unsigned(m_field.size() + 1), index == 0, {}};
                if (index < colours.size()) entry.colour = colours[index];
                if (index == 0)
                    entry.gapSeconds = 0;
                else if (racer.progress > player.progress) {
                    if (auto crossed = Crossing(racer, player.progress))
                        entry.gapSeconds = -std::max(0., seconds - *crossed);
                } else if (auto crossed = Crossing(player, racer.progress))
                    entry.gapSeconds = std::max(0., seconds - *crossed);
                m_field.push_back(std::move(entry));
            }
        }
        std::span<RaceFieldEntry const> Field() const {
            return m_field;
        }

      private:
        struct Sample {
            double distance{}, seconds{};
        };
        struct Racer {
            double previous{}, progress{}, highWater{};
            std::deque<Sample> samples;
        };
        double WrappedDelta(double value) const {
            return value - std::round(value / m_length) * m_length;
        }
        static std::optional<double> Crossing(Racer const &racer, double distance) {
            if (racer.samples.empty() || distance < racer.samples.front().distance || distance > racer.samples.back().distance)
                return {};
            auto next = std::lower_bound(racer.samples.begin(), racer.samples.end(), distance,
                                         [](Sample const &sample, double d) { return sample.distance < d; });
            if (next == racer.samples.begin())
                return next->seconds;
            auto previous = std::prev(next);
            double const fraction = (distance - previous->distance) / (next->distance - previous->distance);
            return previous->seconds + fraction * (next->seconds - previous->seconds);
        }
        double m_length{}, m_previousSeconds{};
        std::vector<Racer> m_racers;
        std::vector<RaceFieldEntry> m_field;
    };
} // namespace OpenNFS
