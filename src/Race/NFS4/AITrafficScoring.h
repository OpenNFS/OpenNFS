#pragma once
#include "AITrafficObservation.h"

namespace OpenNFS::NFS4 {
    // 0x0041a950. Penalize closing traffic using original signed road speeds.
    // Speeds use the same snapshot indices as the observations.
    void ScoreAIClosingTraffic(AILaneScores &scores, AITrafficObservation const &traffic,
        std::span<float const> signedRoadSpeeds, float signedRoadSpeed, float desiredSpeed);
    // 0x0041ab40. Discourage entering an adjacent lane occupied within two rows.
    void ScoreAIAdjacentTraffic(AILaneScores &scores, AITrafficObservation const &traffic);
}
