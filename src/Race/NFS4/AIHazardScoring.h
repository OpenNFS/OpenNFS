#pragma once
#include "AILanePolicy.h"
#include <span>

namespace OpenNFS::NFS4 {
    struct AIHazardContext {
        unsigned row{};
        int lane{};
        bool oppositeDirection{}, reversedRace{};
        float mass{}, inverseMass{};
        bool considerLightObjects{}; // Original vehicle flag 0x10.
    };
    struct AIPlacedHazard { unsigned row{}; int lane{}; bool active{}; };
    struct AIMovingHazard { unsigned row{}; Vector3 position{}; bool active{}; };
    struct AIPhysicalObstacle { unsigned row{}; float lateralOffset{}, mass{}; };

    void ScoreAIPlacedHazards(AILaneScores &scores, float &desiredSpeed, unsigned rowCount,
        AIHazardContext const &context, std::span<AIPlacedHazard const> hazards); // 0x0041a6b0
    void ScoreAIMovingHazards(AILaneScores &scores, RoadScene const &scene,
        AIHazardContext const &context, std::span<AIMovingHazard const> hazards); // 0x0041a5c0
    void ScoreAIPhysicalObstacles(AILaneScores &scores, float &desiredSpeed, RoadScene const &scene,
        AIHazardContext const &context, std::span<AIPhysicalObstacle const> obstacles); // 0x0041a7d0
}
