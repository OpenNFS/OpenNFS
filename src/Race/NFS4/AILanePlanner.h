#pragma once
#include "AIHazardScoring.h"
#include "AITrafficObservation.h"

namespace OpenNFS::NFS4 {
    struct AILanePlanningParameters {
        std::size_t self{};
        float lateralOffset{}, radius{}, halfWidth{};
        float roadSpeed{}, desiredSpeed{}, mass{}, inverseMass{};
        int track{}, trafficSide{};
        bool oppositeDirection{}, reversedRace{}, reversing{};
        bool disableTrafficSide{}, specialVehicle{}, playerVehicle{}, considerLightObjects{};
    };
    struct AILanePlan {
        AILaneFootprint footprint;
        AITrafficObservation traffic;
        AILaneScores scores{};
        unsigned targetRow{};
        int selectedLane{}, avoidanceDirection{};
        float desiredSpeed{}, lateralTarget{};
    };
    // Separate stages allow race policies to contribute scores and adjust speed
    // between observation and environment scoring, before final lane selection.
    [[nodiscard]] AILanePlan ObserveAILanes(RoadScene const &scene, AILanePlanningParameters const &parameters,
        std::span<AIObservedVehicle const> vehicles);
    void ScoreAILaneEnvironment(AILanePlan &plan, RoadScene const &scene, unsigned row,
        AILanePlanningParameters const &parameters, std::span<float const> signedRoadSpeeds,
        std::span<AIPlacedHazard const> placed, std::span<AIMovingHazard const> moving,
        std::span<AIPhysicalObstacle const> physical, bool profileFollowing);
    void SelectAILaneTarget(AILanePlan &plan, RoadRow const &road, AILanePlanningParameters const &parameters);
    // Original common lane-planning stages 0x0041afd0 -> 0x0041b020 -> 0x0041bb10.
    // Desired speed comes from race policy; this stage can reduce it for hazards.
    // Snapshot indices are preserved, and only this car's footprint is refreshed.
    [[nodiscard]] AILanePlan PlanAILanes(RoadScene const &scene, AILanePlanningParameters const &parameters,
        std::span<AIObservedVehicle const> vehicles, std::span<float const> signedRoadSpeeds,
        std::span<AIPlacedHazard const> placedHazards = {}, std::span<AIMovingHazard const> movingHazards = {},
        std::span<AIPhysicalObstacle const> physicalObstacles = {});
}
