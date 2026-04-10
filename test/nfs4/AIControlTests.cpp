#include "../../src/Physics/NFS4/NFS4AIControl.h"
#include "../../src/Physics/NFS4/NFS4AIForces.h"
#include "../../src/Physics/NFS4/NFS4AIDriving.h"
#include "../../src/Race/NFS4/RoadRules.h"
#include "../../src/Race/NFS4/AIRoadTargets.h"
#include "../../src/Race/NFS4/AITargetPolicy.h"
#include "../../src/Race/NFS4/AIHandlingController.h"
#include "../../src/Race/NFS4/AILanePolicy.h"
#include "../../src/Race/NFS4/AITrafficObservation.h"
#include "../../src/Race/NFS4/AITrafficScoring.h"
#include "../../src/Race/NFS4/AIRoadScoring.h"
#include "../../src/Race/NFS4/AIHazardScoring.h"
#include "../../src/Race/NFS4/AILanePlanner.h"
#include "../../src/Race/NFS4/AISpeedPolicy.h"
#include "../../src/Race/NFS4/AIFollowingPolicy.h"
#include "../../src/Race/NFS4/AIPreferredLane.h"
#include "../../src/Race/NFS4/AIManeuverGates.h"
#include "../../src/Race/NFS4/AIManeuverScoring.h"
#include "../../src/Race/NFS4/AIDriverTargets.h"
#include "../../src/Race/NFS4/AIRaceDecision.h"
#include <iostream>
#include <stdexcept>

namespace {
    void Require(bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    }
}

int main() {
    try {
        using namespace OpenNFS::NFS4;
        std::array<AIFollowingVehicle,1> leadCars{{{20,20,2}}};
        AITrafficObservation followingTraffic;
        followingTraffic.ahead[1]={0,1,true};
        AIFollowingParameters following{{30,30,2},40,0,0,0};
        Require(AdjustAIFollowingSpeed(following,followingTraffic,leadCars)==18,
                "close following matches ninety percent of the lead car speed");
        following.speedClass=3;
        Require(AdjustAIFollowingSpeed(following,followingTraffic,leadCars)==20,
                "driver speed class selects exact lead speed at close range");
        following.followState=1; following.followTarget=0;
        Require(AdjustAIFollowingSpeed(following,followingTraffic,leadCars)==40 &&
                RequestAICloseFollowing(false,following,followingTraffic,false,false),
                "pursuit target bypasses ordinary slowdown and requests close following");
        followingTraffic.ahead[1].rowDistance=6;
        Require(!RequestAICloseFollowing(false,following,followingTraffic,false,false) &&
                RequestAICloseFollowing(true,following,followingTraffic,true,true),
                "close-follow request excludes six rows and preserves an earlier request");
        followingTraffic.behind[0]={0,-1,true};
        followingTraffic.behind[1]={0,-1,true};
        AILaneScores clearance{};
        ScoreAIClearance(clearance,2,followingTraffic,leadCars);
        Require(clearance[11][0]==-18 && clearance[10][0]==0 && clearance[11][1]==-6 && clearance[10][2]==5,
                "adjacent rear traffic suppresses open-lane bonus while current rear traffic does not");
        Require(SurfaceSpeedFactor(2,0,false)==1 && AISurfaceGrip(2,0,false)==.75f,
                "desired speed and tire forces retain their different surface tables");
        AICatchUpContext catchUp{true,true,8,2,1,100,0,1,-.2f,60,.2f,60};
        Require(CatchUpSpeedFactor(catchUp)==.65f,"reference leader doubles the position-weighted slowdown");
        catchUp.progress=12;
        Require(CatchUpSpeedFactor(catchUp)==1,"catch-up distance excludes the near-reference region");
        catchUp.progress=13;
        Require(CatchUpSpeedFactor(catchUp)==.65f,"truncated distance threshold includes its endpoint");
        catchUp.progress=-13; catchUp.playerCount=2;
        Require(CatchUpSpeedFactor(catchUp)==1.05f,"multiple players cap positive catch-up after leader scaling");
        AISpeedParameters speedPolicy;
        speedPolicy.profileSpeed=80; speedPolicy.performanceSpeed=100; speedPolicy.raceSpeedFactor=2;
        speedPolicy.surface=8; speedPolicy.weather=2;
        auto speedTarget=CalculateAISpeed(speedPolicy);
        Require(speedTarget.multiplier==.45f && speedTarget.desiredSpeed==36,
                "surface speed factor applies after the race multiplier cap");
        speedPolicy.reversedRace=true;
        Require(CalculateAISpeed(speedPolicy).desiredSpeed==-36,"reverse race signs the final desired speed");
        speedPolicy.oppositeDirection=true; speedPolicy.oppositeSpeed=80;
        Require(CalculateAISpeed(speedPolicy).desiredSpeed==36,"opposite traffic reverses the race direction again");
        RoadScene laneScanRoad;
        laneScanRoad.rows.resize(64);
        for(auto &row : laneScanRoad.rows) {
            row.leftLaneCount=row.rightLaneCount=2;
            row.leftLaneWidth=row.rightLaneWidth=4;
            row.leftWall=row.rightWall=10;
            row.laneMask=65535;
        }
        std::array<AIObservedVehicle,2> planningCars{{{0,{1,1,1},true,false},{1,{7,7,7},true,false}}};
        std::array<float,2> planningSpeeds{30,28};
        std::array<AIPlacedHazard,1> planningHazards{{{1,7,true}}};
        Require(!HasAILaneGap(0) && !HasAILaneGap(0x80000000) && !HasAILaneGap(0x3c) && HasAILaneGap(0x80000001),
                "maneuver mask gate detects internal holes across all thirty-two bits");
        Require(IsAIStartRestricted(1,false,65,0) && !IsAIStartRestricted(1,false,66,0) &&
                IsAIStartRestricted(1,true,14,1) && !IsAIStartRestricted(1,true,15,1),
                "start restriction includes its threshold and accounts for reversed races and grid slots");
        AIRoadTargetParameters maneuver; maneuver.row=0; maneuver.roadSpeed=30;
        Require(!RestrictAIManeuvers(laneScanRoad,maneuver,30,1),"straight wide road permits maneuvers");
        laneScanRoad.rows[63].laneMask=5;
        Require(RestrictAIManeuvers(laneScanRoad,maneuver,-30,1) &&
                !RestrictAIManeuvers(laneScanRoad,maneuver,30,1),
                "road scan uses actual speed direction independently of race-direction lookahead");
        laneScanRoad.rows[63].laneMask=65535;
        laneScanRoad.rows[15].basis[8]=.49f;
        Require(RestrictAIManeuvers(laneScanRoad,maneuver,30,1),"sharp lookahead bend restricts maneuvers");
        laneScanRoad.rows[15].basis[8]=1;
        Require(IsAIRestrictedTrackSection(12,219) && IsAIRestrictedTrackSection(12,338) &&
                !IsAIRestrictedTrackSection(12,339),"track-specific restrictions retain inclusive endpoints");
        AIManeuverParameters passing;
        passing.road=maneuver; passing.signedSpeed=30; passing.desiredSpeed=40;
        passing.halfWidth=1; passing.halfLength=2; passing.progress=1000;
        std::array<AIManeuverVehicle,2> maneuverCars{{{20,2,false},{20,2,true}}};
        AITrafficObservation maneuverTraffic;
        maneuverTraffic.ahead[1]={0,4,true};
        AILaneScores maneuverScores{};
        ScoreAIManeuvers(maneuverScores,laneScanRoad,passing,maneuverTraffic,maneuverCars);
        Require(maneuverScores[9][1]==-30,"near slower traffic receives all four original passing penalties");
        maneuverTraffic.ahead[1].rowDistance=5;
        maneuverScores={};
        ScoreAIManeuvers(maneuverScores,laneScanRoad,passing,maneuverTraffic,maneuverCars);
        Require(maneuverScores[9][1]==-7,"speed-based passing threshold excludes its endpoint");
        passing.speedClass=3; passing.blockingMode=1; passing.racerCount=8; passing.position=1;
        maneuverTraffic.behind[0]={0,-3,true}; maneuverTraffic.behind[1]={1,-3,true};
        maneuverScores={};
        ScoreAIManeuvers(maneuverScores,laneScanRoad,passing,maneuverTraffic,maneuverCars);
        Require(maneuverScores[13]==std::array<int,3>{},"blocking position gate stops later lanes even when they contain a player");
        passing.blockingMode=2;
        ScoreAIManeuvers(maneuverScores,laneScanRoad,passing,maneuverTraffic,maneuverCars);
        Require(maneuverScores[13][0]==0 && maneuverScores[13][1]==15,"player-only blocking skips ordinary rear traffic");
        AILaneScores finalScores{};
        finalScores[3]={-30,-80,-30}; finalScores[12]={6,0,12};
        ResolveAIShoulderScores(finalScores,false);
        Require(finalScores[3]==std::array<int,3>{0,-80,0},"racing-line preference cancels shoulder scores per candidate");
        ResolveAIShoulderScores(finalScores,true);
        Require(finalScores[3]==std::array<int,3>{},"nearby pursuit clears every shoulder score");
        std::array<AISlowVehicle,2> slowCars{{{5,0},{0,-10}}};
        AITrafficObservation slowTraffic;
        slowTraffic.ahead[0]={0,1,true}; slowTraffic.ahead[2]={1,5,true};
        Require(SelectAISlowTrafficRow(5,false,slowTraffic,slowCars)==0,
                "last qualifying slow traffic can overwrite an earlier target with row-zero sentinel");
        slowTraffic.ahead[2].rowDistance=6;
        Require(SelectAISlowTrafficRow(5,false,slowTraffic,slowCars)==5 &&
                SelectAISlowTrafficRow(10,false,slowTraffic,slowCars)==0,
                "slow target excludes distance-six and own-speed-ten boundaries");
        finalScores[7]={-10,10,0};
        Require(ShouldFollowAIRoadProfile(finalScores,laneScanRoad.rows[0],7,7,2,2,1,false,false),
                "profile adoption uses wrapped sum rather than checking each score independently");
        finalScores[7][0]=-11;
        Require(!ShouldFollowAIRoadProfile(finalScores,laneScanRoad.rows[0],7,7,2,2,1,false,false),
                "nonzero traffic score sum prevents profile adoption");
        std::array<std::uint8_t,64> preferredLanes{};
        preferredLanes[2]=10<<4;
        AIRoadProfile preferredProfile{{},preferredLanes,false};
        AIPreferredLaneParameters preferred{62,1,7};
        AILaneScores preferredScores{};
        ScoreAIPreferredLane(preferredScores,laneScanRoad,preferredProfile,preferred);
        Require(preferredScores[12][2]==6,"preferred racing line wraps four rows ahead and weights novice drivers");
        preferred.playerVehicle=true;
        preferredScores={};
        ScoreAIPreferredLane(preferredScores,laneScanRoad,preferredProfile,preferred);
        Require(preferredScores[12][2]==2,"local player preference moves an outer target into the road interior");
        preferredLanes[2]=1<<4;
        bool rejectedPreferredLane=false;
        try { ScoreAIPreferredLane(preferredScores,laneScanRoad,preferredProfile,preferred); }
        catch(std::invalid_argument const &) { rejectedPreferredLane=true; }
        Require(rejectedPreferredLane,"malformed player profile throws instead of reproducing the original infinite loop");
        preferred.oppositeDirection=true;
        preferredScores={};
        ScoreAIPreferredLane(preferredScores,laneScanRoad,preferredProfile,preferred);
        Require(preferredScores[12]==std::array<int,3>{},"opposite traffic skips racing-line preference");
        AILanePlanningParameters planning;
        planning.lateralOffset=2; planning.radius=1; planning.halfWidth=1;
        planning.roadSpeed=30; planning.desiredSpeed=30; planning.mass=1000; planning.inverseMass=.001f;
        planning.trafficSide=1;
        auto plan=PlanAILanes(laneScanRoad,planning,planningCars,planningSpeeds,planningHazards);
        Require(plan.footprint.center==7 && planningCars[0].lanes.center==1 && plan.traffic.ahead[1].vehicle==1,
                "planner refreshes its own footprint without mutating the shared vehicle snapshot");
        Require(plan.desiredSpeed==27 && plan.scores[5][1]==-80 && plan.scores[8][1]==0 && plan.targetRow==12,
                "placed hazards reduce desired speed before closing-traffic penalties are calculated");
        Require(plan.selectedLane==8 && plan.lateralTarget==6,
                "assembled planning selects an open lane beside the hazard");
        planning.playerVehicle=true;
        auto playerPlan=PlanAILanes(laneScanRoad,planning,planningCars,planningSpeeds,planningHazards);
        Require(playerPlan.desiredSpeed==30 && playerPlan.scores[5][1]==0 && playerPlan.scores[8][1]==0 &&
                playerPlan.scores[0]==plan.scores[0] && playerPlan.selectedLane==7,
                "player vehicle gate skips hazards and traffic penalties while preserving road policy");
        std::array<float,64> raceOffsets; raceOffsets.fill(2);
        std::array<std::uint8_t,64> raceLanes; raceLanes.fill(7<<4);
        AIRoadProfile raceProfile{raceOffsets,raceLanes,false};
        std::array<AIRaceVehicleSnapshot,2> raceCars{{{planningCars[0],30,30,2},{planningCars[1],28,28,2}}};
        AIRaceDecisionParameters raceDecision;
        raceDecision.lane=planning; raceDecision.lane.playerVehicle=false;
        raceDecision.speed.profileSpeed=30; raceDecision.speed.performanceSpeed=100;
        raceDecision.speed.driver={2,0,2,true,2};
        raceDecision.progress=1000; raceDecision.followState=1; raceDecision.followTarget=1;
        auto raceResult=DecideAIRace(laneScanRoad,raceProfile,raceDecision,raceCars,planningHazards);
        Require(raceResult.lane.desiredSpeed==27 && raceResult.lane.scores[9][1]==-5 && raceResult.lane.scores[8][1]==0,
                "race pipeline scores passing before hazard slowdown and closing traffic after it");
        AIControllerState raceController;
        AIControllerParameters raceHandling;
        raceController.lateral.applied=1;
        raceController.reverse={true,true,100};
        raceHandling.targets.leadVehicle=true;
        ApplyAIRaceDecision(raceResult,raceController,raceHandling);
        Require(raceHandling.forces.driving.desiredSpeed==27 && raceHandling.targets.lane==7 &&
                raceController.lateral.requested==raceResult.lane.lateralTarget && raceController.lateral.applied==1 &&
                raceController.reverse.reversing && raceHandling.targets.leadVehicle,
                "race decisions feed handling targets without advancing lateral motion or clearing independent pursuit state");
        raceDecision.lane.reversing=true; raceDecision.lane.desiredSpeed=77;
        raceDecision.previousSpeedMultiplier=.85f; raceDecision.profileFollowing=true;
        raceResult=DecideAIRace(laneScanRoad,{},raceDecision,raceCars,planningHazards);
        Require(raceResult.lane.desiredSpeed==77 && raceResult.speedMultiplier==.85f && raceResult.profileFollowing &&
                raceResult.lane.scores[5][1]==0 && raceResult.specifiedRow==0 && !raceResult.closeFollowing,
                "reversing preserves speed and profile state while refreshing observations and clearing transient targets");
        AIRoadLaneContext roadScoring{0,2,7,0,1};
        AILaneScores roadScores{};
        int avoidance=2;
        laneScanRoad.rows[2].laneMask=0;
        ScoreAIRoadLanes(roadScores,avoidance,laneScanRoad,roadScoring);
        Require(roadScores[4]==std::array<int,3>{0,0,0} && avoidance==2,
                "availability scan excludes its endpoint and retains avoidance when current lanes are open");
        laneScanRoad.rows[1].laneMask=0;
        roadScores={};
        ScoreAIRoadLanes(roadScores,avoidance,laneScanRoad,roadScoring);
        Require(roadScores[4]==std::array<int,3>{-65,-65,-65},"unavailable intermediate lanes penalize every affected candidate");
        laneScanRoad.rows[0].laneMask&=~(1u<<8);
        roadScores={};
        ScoreAIRoadLanes(roadScores,avoidance,laneScanRoad,roadScoring);
        Require(roadScores[4]==std::array<int,3>{-200,0,0} && avoidance==1,
                "first unavailable current candidate stops later checks and requests avoidance");
        laneScanRoad.rows[0].laneMask=laneScanRoad.rows[1].laneMask=laneScanRoad.rows[2].laneMask=65535;
        laneScanRoad.rows[2].leftLaneCount=1;
        roadScoring.lane=5;
        roadScores={};
        ScoreAIRoadLanes(roadScores,avoidance,laneScanRoad,roadScoring);
        Require(SelectAILane(roadScores,5)==6,"a lane ending ahead encourages moving toward the road interior");
        AIHazardContext hazardContext{0,7,false,false,1024,1.0f/1024,false};
        std::array<AIPlacedHazard,4> placedHazards{{{1,7,true},{2,7,true},{16,7,true},{1,6,false}}};
        AILaneScores hazardScores{};
        float hazardSpeed=100;
        ScoreAIPlacedHazards(hazardScores,hazardSpeed,64,hazardContext,placedHazards);
        Require(hazardSpeed==81 && hazardScores[5][1]==-160,
                "each active placed hazard inside the exclusive range compounds current-lane slowdown");
        std::array<AIPhysicalObstacle,3> physicalHazards{{{1,2,511},{1,2,512},{1,2,768}}};
        ScoreAIPhysicalObstacles(hazardScores,hazardSpeed,laneScanRoad,hazardContext,physicalHazards);
        Require(hazardSpeed==81 && hazardScores[4][1]==-23,
                "physical-object penalties truncate mass ratios and do not slow at exactly three-quarter mass");
        laneScanRoad.rows[1].basis[0]=0;
        laneScanRoad.rows[1].basis[1]=1;
        std::array<AIMovingHazard,1> movingHazards{{{1,{100,2,0},true}}};
        ScoreAIMovingHazards(hazardScores,laneScanRoad,hazardContext,movingHazards);
        Require(hazardScores[6][1]==-19,"moving hazard lane projection includes the banked road's vertical component");
        std::array<AIObservedVehicle,6> traffic{{
            {0,{7,7,7},true,false}, {97,{7,7,7},true,true}, {99,{7,7,7},true,false},
            {2,{7,6,8},true,false}, {2,{7,7,7},true,false}, {10,{6,6,6},true,false}}};
        auto observation=ObserveAITraffic(traffic,0,100,0,false,false);
        Require(observation.searchRows==10 && observation.behind[1].vehicle==2 && observation.priorityBehind,
                "priority-behind flag remains latched when a nearer ordinary vehicle replaces it");
        Require(observation.ahead[0].vehicle==3 && observation.ahead[1].vehicle==3 && observation.ahead[2].vehicle==3 &&
                !observation.ahead[0].centered && observation.ahead[1].centered && !observation.ahead[2].centered,
                "wide vehicles occupy adjacent candidates and distance ties retain the first vehicle");
        traffic[3].active=traffic[4].active=false;
        observation=ObserveAITraffic(traffic,0,100,0,false,false);
        Require(!observation.ahead[0].vehicle && observation.ahead[0].rowDistance==10,
                "an observation exactly at the search limit does not replace the empty sentinel");
        observation=ObserveAITraffic(traffic,0,100,100,true,false);
        Require(observation.searchRows==43 && observation.ahead[1].vehicle==2 && observation.ahead[1].rowDistance==1,
                "reverse travel swaps ahead and behind, with a truncated speed-based observation range");
        AILaneScores laneScores{};
        traffic[3].active=true;
        observation=ObserveAITraffic(traffic,0,100,40,false,false);
        std::array<float,6> trafficSpeeds{40,40,40,20,40,40};
        ScoreAIClosingTraffic(laneScores,observation,trafficSpeeds,40,60);
        ScoreAIAdjacentTraffic(laneScores,observation);
        Require(SelectAILane(laneScores,7)==6,
                "observed slower traffic spanning lanes discourages its center lane most strongly");
        laneScores={};
        ScoreAIClosingTraffic(laneScores,observation,trafficSpeeds,40,10);
        Require(SelectAILane(laneScores,7)==7,"a faster car ahead does not penalize staying in lane");
        observation.ahead[0]={3,1,true};
        observation.ahead[1]={3,1,true};
        observation.ahead[2]={3,1,true};
        ScoreAIAdjacentTraffic(laneScores,observation);
        Require(SelectAILane(laneScores,7)==7,"nearby adjacent traffic discourages moving sideways, not staying in lane");
        laneScores={};
        Require(SelectAILane(laneScores,7)==7,"equal lane scores retain the current lane");
        laneScores[2]={4,0,4};
        Require(SelectAILane(laneScores,7)==6,"equal better neighbors prefer the left lane");
        laneScores[14][2]=1;
        Require(SelectAILane(laneScores,7)==8,"all fifteen scoring contributors participate in selection");
        laneScores={};
        ScoreAITrafficSide(laneScores,8,false,false,0,false);
        Require(laneScores[0]==std::array<int,3>{0,-3,-3},"traffic side scoring preserves the outer-left zero contribution");
        RoadRow laneRoad;
        laneRoad.leftLaneWidth=laneRoad.rightLaneWidth=4;
        laneRoad.leftLaneCount=laneRoad.rightLaneCount=2;
        laneRoad.leftWall=laneRoad.rightWall=8;
        Require(AILaneTargetOffset(laneRoad,4,1,-1,false)==-8 &&
                AILaneTargetOffset(laneRoad,4,1,-1,true)==-6,
                "avoidance shifts the clamped lane offset and reverses with vehicle direction");
        AIReverseState reverse;
        float reverseOffset=3;
        SetAIReverse(reverse,AIReverseCommand::Begin,10,20);
        UpdateAIReverse(reverse,reverseOffset,30);
        Require(reverse.reversing && reverseOffset==0,"timed reverse retains direction on its final tick");
        reverseOffset=2;
        UpdateAIReverse(reverse,reverseOffset,31);
        Require(!reverse.reversing && !reverse.timed && reverseOffset==2,
                "expired reverse clears its flags without clearing the lateral target");
        SetAIReverse(reverse,AIReverseCommand::Begin,10,20);
        SetAIReverse(reverse,AIReverseCommand::Toggle,0,29);
        Require(reverse.reversing,"toggle cannot interrupt a timed reverse before its deadline");
        SetAIReverse(reverse,AIReverseCommand::Toggle,0,30);
        Require(!reverse.reversing && reverse.timed,"toggle at deadline ends reverse but preserves its timer flag");
        auto pursuit=AIPursuitDirection({1,2,3},{5,7,9},{10,0,-10},true);
        Require(pursuit.x==8 && pursuit.y==5 && pursuit.z==2,"pursuit leads target motion by 0.4 seconds");
        auto heading=CalculateAIHeading(0,{0,0,1});
        Require(heading.vehicleTurns==1 && heading.targetTurns==0 && heading.errorTurns==0,
                "zero fixed heading maps to one turn before heading error wrapping");
        RoadScene targetRoad;
        targetRoad.rows.resize(600);
        AIRoadTargetParameters targetParameters;
        targetParameters.row=598; targetParameters.roadSpeed=60;
        Require(SelectAIRoadTarget(targetRoad,targetParameters)==15,"straight-road lookahead wraps at track end");
        targetRoad.rows[3].basis[6]=1; targetRoad.rows[3].basis[8]=0;
        Require(SelectAIRoadTarget(targetRoad,targetParameters)==3,"lookahead stops at a sufficiently different road direction");
        targetParameters.track=10; targetParameters.row=549;
        targetRoad.rows[554].basis[8]=0;
        Require(SelectAIRoadTarget(targetRoad,targetParameters)==566,"special track section retains its speed-based endpoint");
        targetParameters.row=515; targetParameters.roadSpeed=0; targetParameters.lateralOffset=-2;
        targetParameters.roadRight={1,0,0};
        Require(NormalAIRoadTarget(targetRoad,targetParameters).x==-12,"negative lateral target uses the original track correction");
        std::vector<float> offsets(600,2);
        std::vector<std::uint8_t> lanes(600,0x07);
        lanes[521]=0x10; offsets[521]=7;
        auto profileTarget=ProfileAIRoadTarget(targetRoad,targetParameters,0,{offsets,lanes,false});
        Require(profileTarget.x==7,"profile targeting skips rows whose upper lane nibble is zero");
        Require(ProfileAIRoadTarget(targetRoad,targetParameters,0,{{},{},true}).x==0,
                "disabled profile needs no arrays and supplies zero offset");
        lanes[521]=0;
        bool rejectedProfile=false;
        try { (void)ProfileAIRoadTarget(targetRoad,targetParameters,0,{offsets,lanes,false}); }
        catch (std::invalid_argument const &) { rejectedProfile=true; }
        Require(rejectedProfile,"a profile without usable rows must not hang the race");
        targetRoad.rows[515].leftLaneCount=targetRoad.rows[515].rightLaneCount=1;
        AITargetState targetState{31,0,0};
        AITargetOptions targetOptions;
        targetOptions.lane=0; targetOptions.forwardSpeed=0;
        auto decision=ChooseAITarget(targetRoad,targetParameters,targetState,targetOptions,{});
        Require(targetState.offRoadTicks==32 && decision.direction && decision.direction->x==0,
                "stuck off-road AI alternates to the road centre on bit 5 of its counter");
        targetState.offRoadTicks=1000;
        decision=ChooseAITarget(targetRoad,targetParameters,targetState,targetOptions,{});
        Require(targetState.offRoadTicks==0 && decision.requestRecovery,"prolonged off-road stalling requests recovery");
        targetState={0,9,0}; targetOptions.lane=6;
        decision=ChooseAITarget(targetRoad,targetParameters,targetState,targetOptions,{});
        Require(!decision.direction && decision.requestRecovery && targetState.recoveryAttempts==0,
                "excess recovery attempts return an explicit recovery action without an indeterminate target");
        Require(!AIOutsideRoadLanes(targetRoad.rows[515],4,false) && AIOutsideRoadLanes(targetRoad.rows[515],3,false),
                "one adjacent lane outside the road remains steerable");
        RoadScene lookaheadRoad;
        lookaheadRoad.rows.resize(5);
        lookaheadRoad.rows[0].basis={.5f,.5f,0,0,1,0,0,0,1};
        lookaheadRoad.rows[1].basis={0,1,0,0,1,0,0,0,1};
        Require(AILookaheadLateralSpeed({1,2,3},lookaheadRoad,3,false,false)==1.5f,
                "lookahead wraps forward and retains the banked road's vertical component");
        Require(AILookaheadLateralSpeed({1,2,3},lookaheadRoad,3,true,false)==2 &&
                AILookaheadLateralSpeed({1,2,3},lookaheadRoad,3,false,true)==2 &&
                AILookaheadLateralSpeed({1,2,3},lookaheadRoad,3,true,true)==1.5f,
                "opposite AI travel and reverse race direction combine independently");
        AIAccelerationParameters forceParameters;
        forceParameters.accelerationBySpeed.fill(10);
        forceParameters.maximumSpeed=90; forceParameters.roadSpeed=10; forceParameters.raceMode=1;
        std::uint8_t brake=255;
        Require(AIAccelerationForce(brake,forceParameters)==10 && brake==0,
                "acceleration releases the brake and selects the speed-indexed force");
        forceParameters.scripted=true; forceParameters.speedMultiplier=.5f; forceParameters.roadSpeed=50;
        Require(AIAccelerationForce(brake,forceParameters)==0,"scripted speed limiting precedes overspeed drag");
        forceParameters.scripted=false; forceParameters.roadSpeed=100;
        Require(AIAccelerationForce(brake,forceParameters)==-1,"overspeed returns proportional negative acceleration");
        forceParameters.roadSpeed=10; forceParameters.raceMode=0;
        forceParameters.rearSuspensionDamage={1,1}; forceParameters.engineDamage=forceParameters.aerodynamicDamage=1;
        Require(AIAccelerationForce(brake,forceParameters)==5.0625f,
                "AI applies suspension, engine and aerodynamic damage in sequence");
        forceParameters.remote=forceParameters.remoteCatchup=true;
        forceParameters.remoteRowDifference=-7; forceParameters.remoteResponseBand=5;
        Require(AIAccelerationForce(brake,forceParameters)==12,"near remote catch-up bypasses vehicle damage");
        forceParameters.remoteRowDifference=-8;
        Require(AIAccelerationForce(brake,forceParameters)==15,"remote row window has an exclusive lower boundary");
        AIBrakingParameters braking{0,0,10,20,20,false,false};
        brake=255;
        Require(AIBrakingForce(brake,braking)==0 && brake==255,"already stopped AI retains its brake state");
        braking.speedError=.5f;
        Require(AIBrakingForce(brake,braking)==20 && brake==0,
                "brake light/input release does not erase the returned braking force");
        braking.doubleBraking=braking.remote=true; braking.localForwardSpeed=-1;
        Require(AIBrakingForce(brake,braking)==240 && brake==255,"special, reverse and remote braking multipliers compose");
        Require(AISurfaceGrip(2,1,false)==.6525f && AISurfaceGrip(0,2,true)==.875f,
                "AI surface weather values and blending use the original table");
        AIDrivingParameters driving;
        driving.acceleration.accelerationBySpeed.fill(1);
        driving.acceleration.maximumSpeed=90; driving.acceleration.roadSpeed=30;
        driving.acceleration.raceMode=1;
        driving.planarSpeed=driving.signedRoadSpeed=driving.localForwardSpeed=30;
        driving.desiredSpeed=40; driving.headingError=.5f; driving.lookaheadLateralSpeed=10;
        driving.lateralGripMultiplier=driving.understeerGradient=1; driving.brakeStrength=20;
        auto forces=NormalAIDrivingForces(brake,driving);
        Require(forces.roadAcceleration.z<0 && forces.frontSlip>0 && forces.rearSlip==0 && brake==0,
                "cornering loss can decelerate without changing the earlier braking/slip decision");
        driving.desiredSpeed=20;
        forces=NormalAIDrivingForces(brake,driving);
        Require(forces.roadAcceleration.z==-20 && forces.rearSlip==1.5f && brake==255,
                "braking activates rear slip above the lateral speed threshold");
        driving.acceleration.roadSpeed=0; driving.planarSpeed=0; driving.localYawVelocity=0;
        driving.lookaheadLateralSpeed=0;
        forces=NormalAIDrivingForces(brake,driving);
        Require(forces.yawAcceleration==0 && forces.roadAcceleration.x==0,
                "stationary AI cannot turn from heading or lateral target error alone");
        driving.desiredSpeed=10; driving.localForwardSpeed=0; driving.headingError=0;
        auto slow=SlowAIDrivingForces(brake,driving,0,true);
        Require(slow.bodyAcceleration.z==-1 && brake==0,"reverse AI accelerates backward toward its target");
        driving.localForwardSpeed=-12;
        slow=SlowAIDrivingForces(brake,driving,0,true);
        Require(slow.bodyAcceleration.z==40,"reverse AI brakes forward after exceeding its reverse target");
        auto const identity=OpenNFS::ClassicPhysics::kIdentityBasis;
        OpenNFS::ClassicPhysics::Vector3 yaw{0,2,0};
        LimitAISlowYaw(yaw,{0,0,1},identity,5);
        Require(yaw.y>0 && yaw.y<.1f,"slow AI limits yaw using turning radius and forward velocity");
        yaw={0,2,0};
        LimitAISlowYaw(yaw,{2,0,0},identity,5);
        Require(yaw.y==2,"lateral slides at the speed threshold retain yaw");
        VehicleHandlingState stopped;
        stopped.localVelocity={0,3,4}; stopped.localAngularVelocity={1,2,3};
        stopped.input.velocity={8,9,10}; stopped.input.steering=42;
        HoldStoppedAI(stopped,identity,true,1,4);
        Require(stopped.input.velocity.x==8 && stopped.input.steering==42,"stopped airborne AI is untouched");
        HoldStoppedAI(stopped,identity,false,1,4);
        Require(stopped.input.direction.brakeInput==255 && stopped.input.steering==0 &&
                stopped.input.velocity.z==1.9f && stopped.input.velocity.y==3 && stopped.input.angularVelocity.y==1,
                "grounded stopped AI damps forward motion and yaw while retaining vertical velocity");
        AIRecoveryParameters recovery;
        recovery.driving.acceleration.accelerationBySpeed.fill(10);
        recovery.driving.acceleration.maximumSpeed=90;
        recovery.driving.acceleration.applyClassScaling=true;
        recovery.driving.acceleration.classScaling=2;
        recovery.driving.desiredSpeed=30;
        AILaunchRandom launchRandom{1,257};
        auto recovered=RecoverAIDrivingForces(brake,recovery,launchRandom);
        Require(launchRandom.state==257 && recovered.bodyAcceleration.x==.5f &&
                recovered.yawAcceleration==.25f && recovered.rearSlip==10,
                "selected launch vehicle gets lateral/yaw perturbation and rear slip");
        recovery.vehicleIndex=13; launchRandom={1,257};
        recovered=RecoverAIDrivingForces(brake,recovery,launchRandom);
        Require(launchRandom.state==257 && recovered.bodyAcceleration.x==0 && recovered.rearSlip==0,
                "non-selected launch vehicles still consume the shared AI random stream");
        recovery.driving.acceleration.totalRowsTravelled=20; launchRandom={1,257};
        recovery.localLateralSpeed=5; recovery.driving.acceleration.surfaceGrip=.75f;
        recovery.driving.acceleration.classScaling=0; recovery.gripVariationFlags=28;
        recovered=RecoverAIDrivingForces(brake,recovery,launchRandom);
        Require(launchRandom.state==1 && recovered.bodyAcceleration.x==-8 && recovered.frontSlip==2,
                "launch ends at row 20; low-grip easy recovery reduces lateral correction");
        recovery.driving.acceleration.applyClassScaling=false;
        recovery.driving.acceleration.roadSpeed=20; recovery.driving.acceleration.surfaceGrip=1;
        recovery.driving.localForwardSpeed=20; recovery.driving.planarSpeed=20;
        recovery.driving.lateralGripMultiplier=1;
        auto sliding=SlidingAIDrivingForces(brake,recovery,launchRandom);
        Require(sliding.bodyAcceleration.z<10 && sliding.bodyAcceleration.x<recovered.bodyAcceleration.x &&
                sliding.frontSlip>0 && sliding.rearSlip>sliding.frontSlip,
                "sliding adds longitudinal drag and lateral resistance, with distinct axle slip scales");
        recovery.driving.frontSuspensionDamage={1,1}; recovery.driving.frontWheelDamage={1,1};
        auto damagedSlide=SlidingAIDrivingForces(brake,recovery,launchRandom);
        Require(damagedSlide.bodyAcceleration.z<sliding.bodyAcceleration.z,
                "front suspension and wheel damage increase sliding speed loss");
        AIRecoveryParameters active;
        active.driving.acceleration.maximumSpeed=90;
        active.driving.acceleration.accelerationBySpeed.fill(10);
        active.driving.acceleration.roadSpeed=30;
        active.driving.localForwardSpeed=30; active.driving.desiredSpeed=40; active.driving.planarSpeed=30;
        RoadRow drivingRow;
        drivingRow.leftLaneCount=drivingRow.rightLaneCount=2;
        drivingRow.leftLaneWidth=drivingRow.rightLaneWidth=4;
        AIDrivingContext activeContext;
        Require(SelectAIDrivingMode(active,activeContext,drivingRow)==AIDrivingMode::Normal,"aligned AI chooses normal driving");
        active.driving.lateralOffset=9;
        Require(SelectAIDrivingMode(active,activeContext,drivingRow)==AIDrivingMode::Sliding,"outside-road AI chooses sliding correction");
        activeContext.recoveryUntilTick=1;
        Require(SelectAIDrivingMode(active,activeContext,drivingRow)==AIDrivingMode::Recovery,"collision interval takes priority over sliding");
        activeContext.reversing=true;
        Require(SelectAIDrivingMode(active,activeContext,drivingRow)==AIDrivingMode::Slow,"reverse takes priority over collision recovery");
        activeContext={}; active.driving.lateralOffset=0;
        VehicleHandlingState activeState;
        activeState.localVelocity={0,0,30}; activeState.input.velocity={0,0,30};
        auto activeMode=StepAIDriving(activeState,active,activeContext,drivingRow,identity,identity,launchRandom);
        Require(activeMode==AIDrivingMode::Normal && activeState.input.velocity.z==30.3125f && activeState.worldAcceleration.z==10,
                "selected AI controller feeds original integration in the same step");
        activeContext.remoteController=true; active.driving.localForwardSpeed=-1;
        Require(SelectAIDrivingMode(active,activeContext,drivingRow)==AIDrivingMode::Normal,
                "remote controller uses road speed rather than negative local velocity to select slow driving");
        AIHandlingPreparation preparation;
        preparation.idleRPM=800;
        activeState.input.velocity={1,2,3}; activeState.slipRatio=.5f;
        Require(PrepareAIHandling(activeState,preparation,identity,identity)==AIHandlingDispatch::None &&
                activeState.input.velocity.z==0 && activeState.slipRatio==.5f,
                "race-not-running preparation clears motion but preserves slip ratio");
        preparation.raceRunning=true; preparation.remote=true; preparation.remoteState=4;
        activeState.input.velocity={1,2,3};
        Require(PrepareAIHandling(activeState,preparation,identity,identity)==AIHandlingDispatch::Remote && activeState.localVelocity.z==3,
                "active remote preparation transforms motion before dispatch");
        preparation.disabled=true; activeState.powertrain.rpm=900;
        (void)PrepareAIHandling(activeState,preparation,identity,identity);
        Require(activeState.powertrain.rpm==800 && activeState.slipRatio==0,
                "disabled preparation clears slip and clamps decaying RPM to idle");
        AIGearParameters p;
        p.gearCount=7; p.idleRPM=800; p.redlineRPM=8000; p.shiftDelay=8;
        p.rpmPerSpeed={-150,0,150,110,80,60,45,0};
        p.speedLimit=22.2224f; p.desiredSpeed=30; p.roadSpeed=50;
        AIGearState gears{2,2,800,0};
        UpdateAIGears(gears,p);
        Require(gears.gear==4 && gears.requestedGear==4 && gears.rpm==1200 && gears.shiftTicks==8,
                "AI selects the gear closest to cruising RPM and begins its shift delay");
        p.elapsedTicks=3;
        UpdateAIGears(gears,p);
        Require(gears.gear==4 && gears.rpm==1250 && gears.shiftTicks==5,
                "shift delay uses elapsed ticks while RPM approaches the lower shift target");
        gears={4,4,1000,0}; p.reversing=true; p.roadSpeed=10;
        UpdateAIGears(gears,p);
        Require(gears.gear==0 && gears.rpm==1062 && gears.shiftTicks==8,
                "reverse selects gear zero and truncates the RPM response");
        gears={4,4,1000,1}; p.redlineRPM=1000; p.elapsedTicks=2;
        UpdateAIGears(gears,p);
        Require(gears.rpm==900 && gears.shiftTicks==-1,
                "an in-progress shift can cross zero and is not clamped to idle RPM");

        AILateralTarget target{1,0};
        for (int tick=0;tick<8;++tick) UpdateAILateralTarget(target,.2f,false,999);
        Require(target.applied==1 && target.requested==1,"lateral motion must stop at the requested offset");
        UpdateAILateralTarget(target,.2f,true,-3);
        Require(target.applied==-3 && target.requested==-3,"profile mode immediately replaces both lateral targets");

        Require(OriginalRoadSpeedLimit(0,126)==22.2224f && OriginalRoadSpeedLimit(0,127)==13.889f &&
                OriginalRoadSpeedLimit(0,675)==13.889f && OriginalRoadSpeedLimit(0,676)==22.2224f,
                "track speed sections preserve their original exclusive boundaries");
        Require(OriginalRoadSpeedLimit(11,790)==29.05695f && OriginalRoadSpeedLimit(11,791)==31.2921f &&
                OriginalRoadSpeedLimit(11,1001)==24.58665f,"successive speed-limit sections remain distinct");

        VehicleHandlingState motion;
        motion.input.velocity={10,0,0}; motion.acceleration={4,0,0}; motion.angularAcceleration={1,0,0};
        AIMotionParameters integration{{0,2,0},.5f,2,.5f,.001f,false};
        IntegrateAIMotion(motion,OpenNFS::ClassicPhysics::kIdentityBasis,OpenNFS::ClassicPhysics::kIdentityBasis,integration);
        Require(motion.input.velocity.x==3 && motion.input.velocity.y==.25f && motion.input.angularVelocity.x==.5f,
                "AI combines road and body accelerations before integrating, then damps once per tick");
        Require(motion.input.steering==-4,"AI steering uses signed fixed-point conversion");
        integration.preserveSteering=true; motion.input.steering=321;
        IntegrateAIMotion(motion,OpenNFS::ClassicPhysics::kIdentityBasis,OpenNFS::ClassicPhysics::kIdentityBasis,integration);
        Require(motion.input.steering==321,"remote motion preserves the supplied steering value");
        AIControllerState controller;
        AIControllerParameters controllerParameters;
        controllerParameters.preparation.raceRunning=true;
        controllerParameters.gears=p;
        controllerParameters.targets.lane=7;
        controllerParameters.road.row=0;
        VehicleHandlingState controlled;
        controlled.input.velocity={0,0,3};
        controller.targeting.recoveryAttempts=9;
        auto action=StepAIController(controller,controlled,targetRoad,controllerParameters,{},identity,identity,launchRandom);
        Require(action==AIControllerAction::RecoverVehicle && controller.targeting.recoveryAttempts==0 &&
                controlled.input.velocity.z==3,
                "controller exposes recovery to the race without integrating an undefined target");
        controllerParameters.preparation.mirrorVehicle=true;
        controller.gearShiftTicks=7;
        action=StepAIController(controller,controlled,targetRoad,controllerParameters,{},identity,identity,launchRandom);
        Require(action==AIControllerAction::MirrorVehicle && controller.gearShiftTicks==7,
                "mirror dispatch returns to the race before gear and target updates");
        controllerParameters.preparation.mirrorVehicle=false;
        controllerParameters.stopped=true;
        controller.reverse={true,true,1};
        controllerParameters.driving.raceTick=2;
        action=StepAIController(controller,controlled,targetRoad,controllerParameters,{},identity,identity,launchRandom);
        Require(action==AIControllerAction::Complete && controller.reverse.reversing && controller.gearShiftTicks==6 &&
                controlled.input.direction.brakeInput==255,
                "stopped handling updates gears but does not expire the reverse timer");
        std::cout << "NFS4 AI control tests passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
