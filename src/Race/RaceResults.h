#pragma once
#include "RaceStanding.h"
#include <string>
#include <vector>

namespace OpenNFS {
    struct RacerResult {
        std::string name;
        bool player{};
        RaceStanding standing;
        std::vector<int> lapTicks;
    };
    // Owns its data so it survives race/physics teardown and menu transitions.
    struct RaceResults {
        std::vector<RacerResult> racers;
    };
}
