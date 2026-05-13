#pragma once

#include <algorithm>
#include <array>
#include <functional>
#include <stdexcept>
#include "RaceProgress.h"

namespace OpenNFS::NFS4 {
    enum class RaceStatus : int { Racing = 0, Retired = 1, TimedOut = 2, Finished = 3, Disqualified = 4 };

    struct RaceStatistics {
        int recordedLaps{}, lapStartTick{}, totalTimeTicks{}, leaderLapDifference{};
        std::array<int, 8> lapTimes{};
        std::array<float, 8> lapTopSpeeds{};
        float topSpeed{};
        int previousRow{}, progressAtLastRow{}, lastRowTick{};
        RaceStatus status{RaceStatus::Racing};
        bool stopRequested{};
    };

    struct RaceStatisticsInput {
        int tick{}, startTick{}, lapCount{}, row{}, rowCount{};
        RaceProgress progress;
        float forwardSpeed{}, maximumSpeed{};
        int playerMode{}, vehicleIndex{}, remoteProgress{}, leaderLapTime{};
        bool competitor{true}, limitReportedSpeed{}, mayFinish{true}, remote{}, reversed{};
        bool unlimitedLaps{}, isLeader{};
        // Original 0x0054cfec source. Called only when a capped single-player
        // vehicle improves its current lap's speed; ownership stays with the race.
        std::function<int()> random;
    };

    // 0x0052b400. This records crossings already accepted by the road-progress
    // logic. It does not decide ranking, emit sound, or perform race teardown.
    inline void UpdateRaceStatistics(RaceStatistics &state, RaceStatisticsInput const &input) {
        if (state.recordedLaps < 0 || state.recordedLaps > 8)
            throw std::invalid_argument("NFS4 recorded lap count outside history capacity");
        if (state.recordedLaps < 8 && state.lapTopSpeeds[state.recordedLaps] < input.forwardSpeed) {
            float speed = input.forwardSpeed;
            if (input.limitReportedSpeed) {
                constexpr float multiplayerSpeedOffset = .1f;
                constexpr float randomUnit = 1.f / 65536.f;
                constexpr float speedVariation = 3.f;
                float offset;
                if (input.playerMode >= 2) offset = float(input.vehicleIndex) * multiplayerSpeedOffset;
                else {
                    if (!input.random) throw std::invalid_argument("NFS4 capped speed requires race random source");
                    offset = (float(input.random()) * randomUnit) * speedVariation;
                }
                speed = std::min(speed, input.maximumSpeed - offset);
            }
            state.lapTopSpeeds[state.recordedLaps] = speed;
            state.topSpeed = std::max(state.topSpeed, speed);
        }

        if (input.competitor && state.recordedLaps != input.progress.completedLaps && state.status != RaceStatus::Finished) {
            if (state.recordedLaps == 8) throw std::invalid_argument("NFS4 lap history is full");
            int const lapTime = input.tick - state.lapStartTick;
            state.lapTimes[state.recordedLaps] = lapTime;
            state.lapStartTick = input.tick;
            state.leaderLapDifference = input.isLeader ? 0 : lapTime - input.leaderLapTime;
            state.recordedLaps = input.progress.completedLaps;
            if (!input.unlimitedLaps && state.recordedLaps == input.lapCount && input.mayFinish &&
                state.status != RaceStatus::Disqualified && (!input.remote || input.limitReportedSpeed)) {
                state.status = RaceStatus::Finished;
                state.lastRowTick = input.tick;
                state.progressAtLastRow = input.lapCount * input.rowCount;
                state.totalTimeTicks = input.tick - input.startTick;
                state.stopRequested = true;
            }
        }

        if (state.previousRow != input.row) {
            state.previousRow = input.row;
            if (!input.competitor || (state.status != RaceStatus::Finished && state.status != RaceStatus::Disqualified)) {
                state.lastRowTick = input.tick;
                state.progressAtLastRow = input.remote ? input.remoteProgress :
                    input.rowCount * (state.recordedLaps - input.progress.reverseCrossings) +
                    (input.reversed ? input.rowCount - input.row : input.row);
            }
        }
    }
}
