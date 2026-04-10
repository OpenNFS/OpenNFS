#include "AIRaceDecision.h"

namespace OpenNFS::NFS4 {
    AIRaceDecision DecideAIRace(RoadScene const &scene, AIRoadProfile const &profile,
        AIRaceDecisionParameters const &p, std::span<AIRaceVehicleSnapshot const> vehicles,
        std::span<AIPlacedHazard const> placed, std::span<AIMovingHazard const> moving,
        std::span<AIPhysicalObstacle const> physical) {
        if (p.lane.self >= vehicles.size()) throw std::invalid_argument("NFS4 race decision requires a valid self index");
        std::vector<AIObservedVehicle> observed;
        std::vector<float> speeds;
        std::vector<AIFollowingVehicle> following;
        std::vector<AIManeuverVehicle> maneuvers;
        std::vector<AISlowVehicle> slow;
        for (auto const &vehicle : vehicles) {
            observed.push_back(vehicle.traffic);
            speeds.push_back(vehicle.signedSpeed);
            following.push_back({vehicle.signedSpeed,vehicle.absoluteSpeed,vehicle.halfLength,vehicle.traffic.priority,vehicle.typeTwo});
            maneuvers.push_back({vehicle.signedSpeed,vehicle.halfLength,vehicle.playerVehicle});
            slow.push_back({vehicle.traffic.row,vehicle.signedSpeed});
        }
        AIRaceDecision decision;
        decision.lane=ObserveAILanes(scene,p.lane,observed);
        decision.speedMultiplier=p.previousSpeedMultiplier;
        decision.profileFollowing=p.profileFollowing;
        auto &plan=decision.lane;
        auto const &self=vehicles[p.lane.self];
        auto const &road=scene.rows.at(self.traffic.row);
        if (!p.lane.reversing) {
            if (!profile.disabled && profile.offsets.size()!=scene.rows.size())
                throw std::invalid_argument("NFS4 race decision requires a complete offset profile");
            float const profileOffset=profile.disabled ? 0 : profile.offsets[self.traffic.row];
            auto speedParameters=p.speed;
            speedParameters.track=p.lane.track;
            speedParameters.oppositeDirection=p.lane.oppositeDirection;
            speedParameters.reversedRace=p.lane.reversedRace;
            auto const speed=CalculateAISpeed(speedParameters);
            decision.speedMultiplier=speed.multiplier;
            plan.desiredSpeed=p.stopRequested ? 0 : speed.desiredSpeed;
            AIFollowingParameters follow{following[p.lane.self],plan.desiredSpeed,p.speed.driver.speedClass,
                p.drivingStyle,p.followState,p.followTarget};
            plan.desiredSpeed=AdjustAIFollowingSpeed(follow,plan.traffic,following);
            AIRoadTargetParameters target;
            target.row=self.traffic.row; target.roadSpeed=p.lane.roadSpeed; target.track=p.lane.track;
            target.oppositeDirection=p.lane.oppositeDirection; target.reversedRace=p.lane.reversedRace;
            AIManeuverParameters maneuver{target,self.signedSpeed,plan.desiredSpeed,p.lane.halfWidth,self.halfLength,
                p.speed.driver.speedClass,p.fieldSize,p.progress,p.roadOrderIndex,p.blockingMode,p.racerCount,p.position};
            ScoreAIManeuvers(plan.scores,scene,maneuver,plan.traffic,maneuvers);
            decision.closeFollowing=RequestAICloseFollowing(false,follow,plan.traffic,false,p.closeFollowingDisabled);
            ScoreAIClearance(plan.scores,self.halfLength,plan.traffic,following);
            ScoreAIPreferredLane(plan.scores,scene,profile,{self.traffic.row,p.progress,plan.footprint.center,p.speed.driver,
                p.lane.oppositeDirection,p.lane.reversedRace,p.lane.playerVehicle,p.remoteVehicle});
            if (p.profileFollowing) {
                // 0x00411190: nearest-even lateral error, then the original
                // signed-bit minimum-speed test (also for negative targets).
                float const error=std::abs(float(int(std::nearbyint(p.lane.lateralOffset-profileOffset))));
                if (error > 5) {
                    constexpr float kSpeedLossPerUnit=.005f;
                    constexpr std::int32_t kMinimumSpeedBits=0x4156930c;
                    plan.desiredSpeed=(1-error*kSpeedLossPerUnit)*plan.desiredSpeed;
                    if (std::bit_cast<std::int32_t>(plan.desiredSpeed)<kMinimumSpeedBits)
                        plan.desiredSpeed=std::bit_cast<float>(kMinimumSpeedBits);
                }
            }
            ScoreAILaneEnvironment(plan,scene,self.traffic.row,p.lane,speeds,placed,moving,physical,p.profileFollowing);
            if (!p.profileFollowing) ResolveAIShoulderScores(plan.scores,p.nearbyPursuit);
            bool const start=IsAIStartRestricted(p.fieldSize,p.lane.reversedRace,p.progress,p.roadOrderIndex);
            decision.specifiedRow=SelectAISlowTrafficRow(p.lane.roadSpeed,start,plan.traffic,slow);
            SelectAILaneTarget(plan,road,p.lane);
            decision.profileFollowing=ShouldFollowAIRoadProfile(plan.scores,road,plan.footprint.center,plan.selectedLane,
                p.lane.lateralOffset,profileOffset,p.blockingMode,start,p.lane.oppositeDirection);
        } else SelectAILaneTarget(plan,road,p.lane);
        return decision;
    }
}
