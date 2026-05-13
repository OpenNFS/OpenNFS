#pragma once
#include <optional>

namespace OpenNFS {
    // Game-independent presentation snapshot. Missing timing is not a zero lap.
    struct RaceStanding {
        int lap{1}, lapCount{}, position{}, fieldSize{};
        int elapsedTicks{}, currentLapTicks{}; // 64 ticks per second in NFS3/4.
        std::optional<int> lastLapTicks, bestLapTicks;
        bool finished{};
    };
}
