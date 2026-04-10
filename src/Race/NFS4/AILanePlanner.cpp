#include "AILanePlanner.h"
#include "AIRoadScoring.h"
#include "AIRoadTargets.h"
#include "AITrafficScoring.h"

namespace OpenNFS::NFS4 {
    AILanePlan ObserveAILanes(RoadScene const &scene, AILanePlanningParameters const &parameters,
        std::span<AIObservedVehicle const> vehicles) {
        if (parameters.self >= vehicles.size())
            throw std::invalid_argument("NFS4 lane planning requires a valid self index");
        AILanePlan plan;
        unsigned const row=vehicles[parameters.self].row;
        auto const &road=scene.rows.at(row);
        plan.footprint=CalculateAILaneFootprint(road,parameters.lateralOffset,parameters.radius);
        std::vector<AIObservedVehicle> observed(vehicles.begin(),vehicles.end());
        observed[parameters.self].lanes=plan.footprint;
        ScoreAITrafficSide(plan.scores,plan.footprint.center,parameters.oppositeDirection,
            parameters.reversedRace,parameters.trafficSide,parameters.disableTrafficSide);
        plan.traffic=ObserveAITraffic(observed,parameters.self,unsigned(scene.rows.size()),parameters.roadSpeed,
            parameters.oppositeDirection,parameters.reversedRace);

        plan.desiredSpeed=parameters.desiredSpeed;
        return plan;
    }

    void ScoreAILaneEnvironment(AILanePlan &plan, RoadScene const &scene, unsigned row,
        AILanePlanningParameters const &parameters, std::span<float const> speeds,
        std::span<AIPlacedHazard const> placed, std::span<AIMovingHazard const> moving,
        std::span<AIPhysicalObstacle const> physical, bool profileFollowing) {
        if (parameters.self >= speeds.size())
            throw std::invalid_argument("NFS4 lane scoring requires the calling vehicle's speed");
        if (!profileFollowing) {
            constexpr float kLaneLookaheadSeconds = 2.5f;
            constexpr int kMinimumLookaheadRows = 9, kMaximumLookaheadRows = 50;
            AIRoadTargetParameters target;
            target.row=row;
            target.roadSpeed=parameters.roadSpeed;
            target.oppositeDirection=parameters.oppositeDirection;
            target.reversedRace=parameters.reversedRace;
            target.reversing=parameters.reversing;
            plan.targetRow=SpeedBasedAIRoadTarget(target,unsigned(scene.rows.size()),kLaneLookaheadSeconds,
                kMinimumLookaheadRows,kMaximumLookaheadRows);
            ScoreAIRoadLanes(plan.scores,plan.avoidanceDirection,scene,
                {row,plan.targetRow,plan.footprint.center,parameters.track,parameters.halfWidth,
                 parameters.oppositeDirection,parameters.reversedRace,parameters.specialVehicle});
        }
        if (profileFollowing || !parameters.playerVehicle) {
            AIHazardContext const hazards{row,plan.footprint.center,parameters.oppositeDirection,parameters.reversedRace,
                parameters.mass,parameters.inverseMass,parameters.considerLightObjects};
            ScoreAIPlacedHazards(plan.scores,plan.desiredSpeed,unsigned(scene.rows.size()),hazards,placed);
            ScoreAIMovingHazards(plan.scores,scene,hazards,moving);
            ScoreAIClosingTraffic(plan.scores,plan.traffic,speeds,speeds[parameters.self],plan.desiredSpeed);
            ScoreAIAdjacentTraffic(plan.scores,plan.traffic);
            ScoreAIPhysicalObstacles(plan.scores,plan.desiredSpeed,scene,hazards,physical);
        }
    }

    void SelectAILaneTarget(AILanePlan &plan, RoadRow const &road, AILanePlanningParameters const &parameters) {
        plan.selectedLane=SelectAILane(plan.scores,plan.footprint.center);
        plan.lateralTarget=AILaneTargetOffset(road,plan.selectedLane,parameters.halfWidth,
            plan.avoidanceDirection,parameters.oppositeDirection);
    }

    AILanePlan PlanAILanes(RoadScene const &scene, AILanePlanningParameters const &parameters,
        std::span<AIObservedVehicle const> vehicles, std::span<float const> speeds,
        std::span<AIPlacedHazard const> placed, std::span<AIMovingHazard const> moving,
        std::span<AIPhysicalObstacle const> physical) {
        if (speeds.size()!=vehicles.size())
            throw std::invalid_argument("NFS4 lane planning requires matching vehicle and speed snapshots");
        auto plan=ObserveAILanes(scene,parameters,vehicles);
        unsigned const row=vehicles[parameters.self].row;
        ScoreAILaneEnvironment(plan,scene,row,parameters,speeds,placed,moving,physical,false);
        SelectAILaneTarget(plan,scene.rows.at(row),parameters);
        return plan;
    }
}
