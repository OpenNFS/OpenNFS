#pragma once

#include "RaceRanking.h"
#include "../RaceStanding.h"
#include "../../Physics/NFS4/NFS4Simulation.h"

namespace OpenNFS::NFS4 {
    // Owns race timing/ranking independently of physics and AI decisions.
    class RaceRules {
      public:
        explicit RaceRules(int laps) : m_lapCount(laps) {
            if (laps < 1 || laps > 8) throw std::invalid_argument("High Stakes races require one to eight laps");
        }
        void Register(SimulationVehicle &vehicle) {
            m_vehicles.push_back(&vehicle);
            m_racers.emplace_back();
        }
        void RecordStatistics(RoadScene const &road, SimulationContext const &context) {
            if (!m_initialized) {
                for (auto &racer : m_racers) racer.statistics.lapStartTick = context.raceStartTick;
                m_initialized = true;
            }
            for (unsigned i = 0; i < m_vehicles.size(); ++i) {
                auto const &vehicle = *m_vehicles[i];
                auto const &state = vehicle.state;
                auto &racer = m_racers[i];
                RaceStatisticsInput input;
                input.tick = int(context.tick); input.startTick = context.raceStartTick;
                input.lapCount = m_lapCount; input.rowCount = int(road.rows.size());
                input.row = int(state.preparedRoad.contact.row); input.progress = state.raceProgress;
                input.forwardSpeed = state.handling.localVelocity.z;
                input.maximumSpeed = vehicle.parameters.handling.vehicle.input.gears.maximumSpeed;
                input.vehicleIndex = int(i); input.reversed = context.reversedRace;
                input.limitReportedSpeed = !vehicle.parameters.road.playerVehicle;
                input.isLeader = racer.position == 1;
                for (auto const &leader : m_racers) {
                    int const lap = racer.statistics.recordedLaps;
                    if (leader.position == 1 && lap >= 0 && lap < 8) input.leaderLapTime = leader.statistics.lapTimes[lap];
                }
                input.random = [this] {
                    m_randomSeed = m_randomSeed * 0x41c64e6du + 0x3039u;
                    return int((m_randomSeed >> 16) & 0x7fffu);
                };
                UpdateRaceStatistics(racer.statistics, input);
            }
        }
        void FinishTick(SimulationContext const &context) {
            m_tick = int(context.tick) + 1;
            m_startTick = context.raceStartTick;
            m_order = RankRaceField(m_racers, 0);
        }
        [[nodiscard]] RaceStanding Standing(unsigned index) const {
            auto const &racer = m_racers.at(index);
            auto const &statistics = racer.statistics;
            RaceStanding result;
            result.lapCount = m_lapCount;
            result.lap = std::min(statistics.recordedLaps + 1, m_lapCount);
            result.position = racer.position; result.fieldSize = int(m_order.size());
            result.finished = statistics.status == RaceStatus::Finished;
            result.elapsedTicks = result.finished ? statistics.totalTimeTicks : std::max(0, m_tick - m_startTick);
            result.currentLapTicks = std::max(0, m_tick - statistics.lapStartTick);
            for (int i = 0; i < std::min(statistics.recordedLaps, 8); ++i) {
                int const ticks = statistics.lapTimes[i];
                result.lastLapTicks = ticks;
                if (!result.bestLapTicks || ticks < *result.bestLapTicks) result.bestLapTicks = ticks;
            }
            if (result.finished && result.lastLapTicks) result.currentLapTicks = *result.lastLapTicks;
            return result;
        }
        [[nodiscard]] std::vector<int> LapTicks(unsigned index) const {
            auto const &statistics = m_racers.at(index).statistics;
            return {statistics.lapTimes.begin(), statistics.lapTimes.begin() + std::min(statistics.recordedLaps, 8)};
        }
      private:
        int m_lapCount{}, m_tick{}, m_startTick{};
        bool m_initialized{};
        // OpenNFS session seed. Original frontend seeding/shared CRT ownership remains external.
        std::uint32_t m_randomSeed{1};
        std::vector<SimulationVehicle *> m_vehicles;
        std::vector<RankedRacer> m_racers;
        std::vector<unsigned> m_order;
    };
}
