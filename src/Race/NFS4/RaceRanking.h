#pragma once

#include <span>
#include <vector>
#include "RaceStatistics.h"

namespace OpenNFS::NFS4 {
    struct RankedRacer {
        RaceStatistics statistics;
        bool competitor{true}, excluded{}, networkPlayer{}, disconnected{};
        int position{}; // Zero means excluded from the ranked field.
    };

    // 0x0052ae40 deliberately returns +1, never zero, for exact ties. Do not
    // substitute a stable sort: the original short-field sort swaps those ties.
    inline int CompareRacePosition(RankedRacer const &first, RankedRacer const &second) {
        auto const &a = first.statistics;
        auto const &b = second.statistics;
        bool const firstFinished = first.competitor && a.status == RaceStatus::Finished;
        bool const secondFinished = second.competitor && b.status == RaceStatus::Finished;
        if (firstFinished && secondFinished) return a.totalTimeTicks < b.totalTimeTicks ? -1 : 1;
        if (firstFinished) return -1;
        if (secondFinished) return 1;
        if (a.progressAtLastRow > b.progressAtLastRow) return -1;
        if (a.progressAtLastRow == b.progressAtLastRow && a.lastRowTick < b.lastRowTick) return -1;
        return 1;
    }

    // 0x0052af70 plus the short-field path of 0x005476a8. Ordinary races have
    // setup exposes eight racers; the CRT switches algorithms at sixteen entries.
    inline std::vector<unsigned> RankRaceField(std::span<RankedRacer> racers, int playerMode) {
        std::vector<unsigned> order;
        for (unsigned i = 0; i < racers.size(); ++i) {
            auto &racer = racers[i];
            racer.position = 0;
            if (racer.excluded || (racer.competitor && racer.statistics.status == RaceStatus::Disqualified) ||
                (racer.networkPlayer && playerMode >= 2 && racer.disconnected)) continue;
            order.push_back(i);
        }
        if (order.size() >= 16) throw std::invalid_argument("Original short-field ranking supports fewer than sixteen racers");
        // Preserve both original passes, including the first pass's stride.
        for (int gap : {3, 1}) {
            for (int i = gap; i < static_cast<int>(order.size()); i += gap) {
                for (int j = i; j > 0; j -= gap) {
                    if (CompareRacePosition(racers[order[j-gap]], racers[order[j]]) <= 0) break;
                    std::swap(order[j-gap], order[j]);
                }
            }
        }
        for (unsigned i = 0; i < order.size(); ++i) racers[order[i]].position = int(i + 1);
        return order;
    }
}
