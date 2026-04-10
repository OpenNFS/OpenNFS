#pragma once
#include "../../Physics/NFS4/NFS4Recovery.h"
#include <array>

namespace OpenNFS::NFS4 {
    struct AILaneFootprint { int center{}, left{}, right{}; };
    // Fifteen independent contributors score left, current and right lanes.
    // Observation/policy code owns these values; selection has no vehicle pointers.
    using AILaneScores = std::array<std::array<int,3>,15>;

    [[nodiscard]] AILaneFootprint CalculateAILaneFootprint(RoadRow const &row, float lateralOffset, float radius);
    void ScoreAITrafficSide(AILaneScores &scores, int currentLane, bool oppositeDirection,
                            bool reversedRace, int trafficSide, bool disabled);
    [[nodiscard]] int SelectAILane(AILaneScores const &scores, int currentLane);
    [[nodiscard]] float AILaneTargetOffset(RoadRow const &row, int selectedLane, float halfWidth,
                                           int avoidanceDirection, bool oppositeDirection);
}
