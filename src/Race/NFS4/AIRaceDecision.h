#pragma once
#include "AILanePlanner.h"
#include "AISpeedPolicy.h"
#include "AIFollowingPolicy.h"
#include "AIManeuverScoring.h"
#include "AIPreferredLane.h"
#include "AIDriverTargets.h"

namespace OpenNFS::NFS4 {
    struct AIRaceVehicleSnapshot {
        AIObservedVehicle traffic;
        float signedSpeed{}, absoluteSpeed{}, halfLength{};
        bool typeTwo{}, playerVehicle{};
    };
    struct AIRaceDecisionParameters {
        AILanePlanningParameters lane;
        AISpeedParameters speed;
        int drivingStyle{}, followState{}, fieldSize{}, progress{}, roadOrderIndex{}, blockingMode{}, racerCount{}, position{};
        std::optional<std::size_t> followTarget;
        bool stopRequested{}, profileFollowing{}, nearbyPursuit{}, closeFollowingDisabled{}, remoteVehicle{};
        float previousSpeedMultiplier{1};
    };
    struct AIRaceDecision {
        AILanePlan lane;
        float speedMultiplier{1};
        unsigned specifiedRow{};
        bool closeFollowing{}, profileFollowing{};
    };

    // Ordinary-race decisions within state 1 of 0x004123a0. Race ownership,
    // pursuit awareness, recovery and transitions remain outside this pipeline.
    // Snapshot indices are stable throughout the complete decision.
    [[nodiscard]] AIRaceDecision DecideAIRace(RoadScene const &scene, AIRoadProfile const &profile,
        AIRaceDecisionParameters const &parameters, std::span<AIRaceVehicleSnapshot const> vehicles,
        std::span<AIPlacedHazard const> placed = {}, std::span<AIMovingHazard const> moving = {},
        std::span<AIPhysicalObstacle const> physical = {});
}
