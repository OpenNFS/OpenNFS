#include "../../src/Physics/NFS4/NFS4Handling.h"
#include "../../src/Physics/NFS4/NFS4RigidBody.h"
#include "../../src/Physics/NFS4/NFS4RoadResponse.h"
#include "../../src/Physics/NFS4/NFS4Schedule.h"
#include "../../src/Physics/NFS4/NFS4BodyCollision.h"
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
    void Require(bool value, char const *message) {
        if (!value) throw std::runtime_error(message);
    }
}
int main() {
    try {
        using namespace OpenNFS::NFS4;
        RoadsideState roadsideState;
        CollisionBody roadsideCar;
        RoadsideObject breakable{{}, 128, 65535, 2};
        roadsideCar.body.velocity = {5, 0, 0};
        Require(roadsideState.Resolve(roadsideCar, breakable).response == RoadsideResponse::Solid,
                "slow contact must not consume a breakable object");
        roadsideCar.body.velocity.x = 30;
        Require(roadsideState.Resolve(roadsideCar, breakable).response == RoadsideResponse::Broken,
                "fast contact must consume the shared roadside state");
        auto duplicate = breakable;
        duplicate.position[0] = 65536;
        Require(roadsideState.Resolve(roadsideCar, duplicate).response == RoadsideResponse::None,
                "another block reference to the same object must see its broken state");
        roadsideState.Reset();
        Require(roadsideState.Resolve(roadsideCar, duplicate).response == RoadsideResponse::Broken,
                "a new race must restore roadside objects");
        PhysicsSchedule schedule;
        std::vector<unsigned> trace;
        for (unsigned car=0;car<2;++car) {
            for (unsigned stage=0;stage<2;++stage) {
                schedule.Add(UpdateRate::Handling32Hz,kVehiclePhysicsPriority,
                    [&,car,stage](std::uint32_t tick) { trace.push_back(tick*100+car*10+stage); });
                schedule.Add(UpdateRate::Motion64Hz,kVehiclePhysicsPriority,
                    [&,car,stage](std::uint32_t tick) { trace.push_back(tick*100+50+car*10+stage); });
            }
        }
        schedule.Add(UpdateRate::Handling32Hz,kRoadPreparationPriority,
            [&](std::uint32_t tick) { trace.push_back(tick*100+99); });
        schedule.Add(UpdateRate::Motion64Hz,0,{});
        schedule.RunTick(0); schedule.RunTick(1);
        Require(trace==std::vector<unsigned>{99,0,1,10,11,50,51,60,61,150,151,160,161},
                "road/handling pairs stay per vehicle; the even-tick queue precedes motion");
        schedule.Clear(); schedule.RunTick(2);
        Require(trace.size()==13,"cleared race callbacks do not survive into the next race");
        CollisionBody collisionA,collisionB;
        collisionA.body.mass=collisionB.body.mass=1000;
        collisionA.body.inverseMass=collisionB.body.inverseMass=.001f;
        collisionA.body.inertia=collisionB.body.inertia={1000,1000,1000};
        collisionA.body.half=collisionB.body.half={1,1,1};
        collisionA.airborne=collisionB.airborne=true;
        collisionB.body.position={8,0,0};
        BodyPairContact pairContact{{},{},{7,8,9}};
        Require(!ResolveBodyPair(collisionA,collisionB,pairContact) && pairContact.point.x==7 &&
                collisionA.body.position.x==0 && collisionB.body.position.x==8,
                "a missed pair leaves body poses and the last accepted world contact unchanged");
        collisionB.body.position={0,0,0};
        Require(ResolveBodyPair(collisionA,collisionB,pairContact) &&
                collisionA.body.position.x==0 && collisionB.body.position.x==0,
                "coincident centers terminate at the original iteration cap without inventing a separation direction");
        collisionB.body.position={1.5f,0,0};
        collisionB.disabled=true;
        Require(ResolveBodyPair(collisionA,collisionB,pairContact) && collisionA.body.position.x<-.5f &&
                collisionB.body.position.x==1.5f,
                "the complete solver separates overlapping boxes while preserving the fixed body's pose");
        BodyCollisionPass collisionPass;
        collisionA.body.position={0,0,0}; collisionB.body.position={1.5f,0,0};
        collisionA.radius=collisionB.radius=2;
        collisionPass.Submit(collisionB,{},pairContact);
        collisionPass.Clear();
        collisionPass.Submit(collisionA,{},pairContact);
        Require(collisionA.body.position.x==0,
                "clearing the candidate pass drops bodies from the preceding simulation tick");
        collisionPass.Submit(collisionB,{},pairContact);
        Require(collisionA.body.position.x<-.5f && collisionB.body.position.x==1.5f,
                "later submissions resolve against earlier eligible bodies");
        collisionA.body.position={0,0,0}; collisionA.body.clearance=0;
        std::array<RoadsideObject,3> roadside{};
        roadside[0].radius=512; roadside[0].flags=1; roadside[0].stateIndex=7;
        roadside[1]=roadside[0]; roadside[1].flags=0;
        roadside[2]=roadside[0]; roadside[2].position[0]=100*65536;
        unsigned selectedObjects=0;
        ResolveRoadsideObjects(collisionA,roadside,[&](CollisionBody const &,RoadsideObject const &object) {
            Require(object.stateIndex==7,"roadside records retain their state-table identity");
            ++selectedObjects; return RoadsideResponse::None;
        });
        Require(selectedObjects==1,"disabled and distant roadside records do not trigger state transitions");
        bool broken=false;
        Require(SelectRoadsideResponse({10.5f,0,0},2,false,broken).response==RoadsideResponse::Solid && !broken,
                "nearest-even conversion keeps a 10.5-speed breakable object solid");
        auto breakRequest=SelectRoadsideResponse({11,0,0},2,false,broken);
        Require(broken && breakRequest.response==RoadsideResponse::Broken && breakRequest.breakAnimation==2,
                "the first qualifying impact consumes the intact state and requests the slow animation");
        Require(SelectRoadsideResponse({30,0,0},2,false,broken).response==RoadsideResponse::None,
                "subsequent impacts do not reactivate a broken object");
        CollisionStepState stepState{2,0,false,true};
        RoadPreparationState preparedRoad;
        RoadScene unusedRoad;
        BodyCollisionPass stepPairs;
        (void)StepCollisions(collisionA,stepState,preparedRoad,{unusedRoad,{},{}},stepPairs,pairContact,{},{});
        Require(stepState.cooldown==1,"inactive bodies still decrement their collision cooldown");
        collisionA.body.position={0,0,0}; collisionB.body.position={1.5f,0,0};
        collisionA.vehicle=true; collisionA.playerIndex=1;
        stepState={0,0,true,true};
        BodyCollisionFilter localOnly{true,true,0};
        (void)StepCollisions(collisionA,stepState,preparedRoad,{unusedRoad,{},{}},stepPairs,pairContact,localOnly,{});
        stepPairs.Submit(collisionB,localOnly,pairContact);
        Require(collisionA.body.position.x==0,"excluded remote vehicles do not enter the shared pair candidate list");
        stepPairs.Clear(); stepState.cooldown=1;
        (void)StepCollisions(collisionA,stepState,preparedRoad,{unusedRoad,{},{}},stepPairs,pairContact,{},{});
        stepPairs.Submit(collisionB,{},pairContact);
        Require(stepState.cooldown==0 && collisionA.body.position.x<-.5f,
                "a cooldown of one expires before this tick's pair processing");
        TorqueCurve curve{};
        curve[0] = 100;
        curve[20] = 600;
        Require(TorqueAtRPM(curve, -100, 0, 1) == 100, "negative RPM clamps to the first sample");
        Require(TorqueAtRPM(curve, 12000, 0, 1) == 600, "over-range RPM clamps rather than extrapolating");
        Require(TorqueAtRPM(curve, 0, 1, 0) == 75 && TorqueAtRPM(curve, 0, 1, 2) == 75,
                "damage reduces torque in both damage-enabled modes");
        Require(TorqueAtRPM(curve, 0, 1, 1) == 100, "other modes bypass engine damage");
        Require(SlipRatio(2, 5) == 0 && SlipRatio(2, -5) == 0 && SlipRatio(2, 4) == 0,
                "original slip cutoff includes five metres per second");
        Require(SignedPlanarSpeed(3, 4) == 5 && SignedPlanarSpeed(3, -4) == -5 && SignedPlanarSpeed(3, 0) == 3,
                "planar speed uses Euclidean magnitude and the original reverse condition");
        Require(!std::signbit(SignedPlanarSpeed(0, 0)), "stationary speed retains positive zero");
        Require(std::signbit(YawResistance(1,30,1000,.001f,2,true)),
                "airborne yaw resistance retains the original negative zero");
        Require(SteeringTurns(256,0,0,360,false,false,{}) == 1 &&
                SteeringTurns(-256,0,0,360,false,false,{}) == -1,
                "High Stakes clamps steering output in both directions");
        std::array<float,4> const rightDamage{0,1,0,1};
        Require(SteeringTurns(128,0,0,30,false,false,rightDamage) < SteeringTurns(128,0,0,30,false,false,{}) &&
                SteeringTurns(-128,0,0,30,false,false,rightDamage) == SteeringTurns(-128,0,0,30,false,false,{}),
                "right-side wheel damage weakens only positive steering");
        Matrix3 basis = kIdentityBasis;
        float accumulated = 0;
        std::uint8_t countdown = 1;
        float const threshold = std::bit_cast<float>(0x37fba882u);
        IntegrateOrientation(basis,{0,threshold * 63,0},accumulated,countdown,64);
        Require(basis == kIdentityBasis && accumulated == 0 && countdown == 1,
                "sub-threshold rotation leaves both basis and normalization state unchanged");
        IntegrateOrientation(basis,{0,threshold * 64,0},accumulated,countdown,64);
        Require(basis != kIdentityBasis && accumulated == 0 && countdown == 64,
                "threshold rotation executes and expired normalization countdown resets to callback frequency");
        Vector3 position{0,1,0}, velocity{0,-10,0}, angular{};
        auto const contact = ResolveBodyPlane(position,velocity,angular,kIdentityBasis,{1,1,2},0,true,1,
                                              {0,0,0},{0,1,0},1000,.001f,{1000,1000,1000},.75f,1,0);
        Require(!contact.approaching && velocity.y == -10,
                "a hull touching the distance threshold does not generate a contact");
        position.y = .9f;
        auto const penetration = ResolveBodyPlane(position,velocity,angular,kIdentityBasis,{1,1,2},0,true,1,
                                                  {0,0,0},{0,1,0},1000,.001f,{1000,1000,1000},.75f,1,0);
        Require(penetration.approaching && penetration.impact > 0 && position.y == 1 && velocity.y > -10,
                "penetrating hull is depenetrated and its approaching velocity receives collision response");
        Matrix3 road = kIdentityBasis;
        road[4] = .1f;
        Require(RoadHeight({1,2,3},road,{0,0,0}) == -32000,
                "road-height sentinel includes the minimum normal-Y boundary");
        AerodynamicState air{true,true,false,false,1,10,.1f,0};
        velocity = {0,0,32};
        ApplyAerodynamics(velocity,kIdentityBasis,air);
        Require(velocity.y == 0 && velocity.z < 32,
                "downforce excludes exactly ten metres per second while airborne drag still applies");
        OriginalRandom random{123};
        BodyOscillationState oscillation{1,2,3,4};
        TriggerSettledOscillation(-1,1,oscillation,random);
        Require(random.state == 123 && oscillation.pitchTicks == 2,
                "airborne bodies do not consume settled-animation randomness");
        TriggerSettledOscillation(1,0,oscillation,random);
        Require(random.state == 123 && oscillation.rollTicks == 4,
                "upright landings preserve the animation and random stream");
        auto expectedRandom = random;
        for (unsigned i = 0; i < 4; ++i) (void)expectedRandom.Next();
        TriggerSettledOscillation(-1,0,oscillation,random);
        Require(random.state == expectedRandom.state && oscillation.pitchTicks >= 24 &&
                oscillation.pitchTicks <= 35 && oscillation.rollTicks >= 24 && oscillation.rollTicks <= 35,
                "inverted settling consumes exactly four draws from the shared stream");
        RoadBodyState supportedBody{};
        supportedBody.half = {1,1,2};
        RoadScene emptyScene{};
        RoadContact emptyContact{};
        Require(IsBodySupported(supportedBody,emptyScene,emptyContact,false),
                "an upright box is geometrically supported without assistance");
        supportedBody.shape = 3;
        Require(!IsBodySupported(supportedBody,emptyScene,emptyContact,false) &&
                IsBodySupported(supportedBody,emptyScene,emptyContact,true),
                "assistance bypasses the shape-three support restriction when upright");
        std::cout << "High Stakes handling and body boundary tests passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
