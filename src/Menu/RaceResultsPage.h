#pragma once
#include "../Race/RaceResults.h"
#include "../UI/UIManager.h"
#include <algorithm>
#include <format>

namespace OpenNFS {
    inline std::string RaceTimeText(int ticks) {
        int const hundredths = std::max(0, ticks) * 100 / 64;
        return std::format("{}:{:02}.{:02}", hundredths / 6000, (hundredths / 100) % 60, hundredths % 100);
    }

    inline void PopulateRaceResults(UIManager &ui, RaceResults const &results) {
        auto racers = results.racers;
        std::stable_sort(racers.begin(), racers.end(), [](auto const &a, auto const &b) {
            return a.standing.position < b.standing.position;
        });
        for (unsigned row = 0; row < 8; ++row) {
            std::string const id = "result" + std::to_string(row);
            for (auto column : {"Position", "Name", "Laps", "Best", "Total"}) ui.SetText(id + column, "");
            if (row >= racers.size()) continue;
            auto const &racer = racers[row];
            auto const &standing = racer.standing;
            ui.SetText(id + "Position", std::to_string(standing.position));
            ui.SetText(id + "Name", racer.player ? "YOU" : racer.name);
            ui.SetText(id + "Laps", std::format("{}/{}", racer.lapTicks.size(), standing.lapCount));
            ui.SetText(id + "Best", standing.bestLapTicks ? RaceTimeText(*standing.bestLapTicks) : "--:--.--");
            ui.SetText(id + "Total", standing.finished ? RaceTimeText(standing.elapsedTicks) : "Unfinished");
            if (racer.player) {
                ui.SetText("resultSummary", std::format("Position {} of {}    Total {}    Best lap {}",
                    standing.position, standing.fieldSize, RaceTimeText(standing.elapsedTicks),
                    standing.bestLapTicks ? RaceTimeText(*standing.bestLapTicks) : "--:--.--"));
                std::string laps;
                for (std::size_t i = 0; i < racer.lapTicks.size(); ++i) {
                    if (!laps.empty()) laps += "     ";
                    laps += std::format("Lap {}: {}", i + 1, RaceTimeText(racer.lapTicks[i]));
                }
                ui.SetText("resultLaps", laps);
            }
        }
    }
}
