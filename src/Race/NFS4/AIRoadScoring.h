#pragma once
#include "AILanePolicy.h"

namespace OpenNFS::NFS4 {
    struct AIRoadLaneContext {
        unsigned row{}, targetRow{};
        int lane{}, track{};
        float halfWidth{};
        bool oppositeDirection{}, reversedRace{}, specialVehicle{}; // Original vehicle flag 0x01.
    };
    // 0x0041a180, 0x00419d10, 0x0041a290, in original caller order. Changes
    // narrowing, shoulder and availability scores, plus the avoidance direction.
    // Target row is supplied by the driver's lookahead policy.
    void ScoreAIRoadLanes(AILaneScores &scores, int &avoidanceDirection,
                          RoadScene const &scene, AIRoadLaneContext const &context);
}
