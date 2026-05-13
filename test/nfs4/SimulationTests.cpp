#include "../../src/Physics/NFS4/NFS4Simulation.h"
#include "../../src/Physics/NFS4/NFS4Scenery.h"
#include "../../src/Physics/NFS4/NFS4Recovery.h"
#include "../../src/Physics/NFS4/NFS4Damage.h"
#include "../../src/Physics/NFS4/NFS4AIDriving.h"
#include "../../src/Race/NFS4/AIHandlingController.h"
#include "../../src/Race/NFS4/AISimulationAdapter.h"
#include "../../src/Race/NFS4/AIDriverCaches.h"
#include "../../src/Race/NFS4/RaceVehicleOrder.h"
#include "../../src/Race/NFS4/AIRaceSimulation.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
    using namespace OpenNFS::NFS4;

    void Require(bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    }

    RoadScene StraightRoad(unsigned rowCount = 8) {
        RoadScene scene;
        RoadBlock block;
        block.minimum = {-100, 0, -100};
        block.maximum = {100, 0, float(rowCount)*1000-100};
        block.rowCount = rowCount;
        for (unsigned row = 0; row < rowCount; ++row) {
            float const z = float(row) * 1000;
            scene.rows.push_back({{0, 0, z}});
            RoadPolygon polygon;
            polygon.vertices = {{{100, 0, z + 900}, {-100, 0, z + 900}, {-100, 0, z - 100}, {100, 0, z - 100}}};
            block.polygons.push_back(polygon);
        }
        scene.blocks.push_back(block);
        return scene;
    }

    SimulationVehicle TestVehicle(RoadScene const &scene, Vector3 position) {
        SimulationVehicle vehicle;
        auto &p = vehicle.parameters.handling.vehicle;
        p.input.gears.gearCount = 7;
        p.input.gears.redlineRPM = 8000;
        p.input.gears.maximumSpeed = 90;
        p.input.gears.rpmPerSpeed = {-150, 0, 150, 110, 80, 60, 45, 0};
        p.powertrain.torque.fill(300);
        std::array<float,8> efficiency;
        efficiency.fill(.9f);
        auto const derived = CalibratePowertrain(7, 8000, 1500, 90, p.input.gears.rpmPerSpeed,
                                                 efficiency, p.powertrain.torque, true, 1);
        p.input.gears.speedPerRPM = derived.speedPerRPM;
        p.powertrain.torqueMultiplier = derived.torqueMultiplier;
        p.powertrain.dragCoefficient = derived.dragCoefficient;
        p.powertrain.gears = p.input.gears;
        p.powertrain.idleRPM = p.input.direction.idleRPM = 800;
        p.powertrain.tuningEnabled = p.input.tuningEnabled = p.tires.tuningEnabled = true;
        p.powertrain.engineBraking = .5f;
        p.input.brakeRise.fill(24);
        p.input.brakeRelease.fill(24);
        p.input.steeringRise = 16;
        p.input.steeringReturn = 24;
        p.tires.lateralGripMultiplier = 3.5f;
        p.tires.redlineRPM = 8000;
        p.tires.maximumSlip = 100;
        p.tires.minimumSteeringAcceleration = 50;
        p.tires.antiLockBrakes = true;
        p.turningCircleRadius = 11;
        p.driveFrontFraction = .5f;
        p.brakeStrength = 20;
        p.brakeFrontFraction = .6f;
        p.gripFrontFraction = .55f;
        p.loadTransferScale = .1f;
        p.grip.downforce = .01f;
        vehicle.parameters.handling.friction = .98f;
        vehicle.parameters.weatherGripLoss = {.85f, .7f, .6f};
        auto &road = vehicle.parameters.road;
        road.playerVehicle = true;
        road.aerodynamics.vehicle = true;
        road.aerodynamics.downforce = p.grip.downforce;
        road.landing.vehicle = road.landing.hasPerformance = road.landing.supportAssist = true;
        road.landing.suspensionStiffness = 1;
        vehicle.state.collision = PrepareCollisionBody(1500, {1, .5f, 2}, 2, .5f);
        vehicle.state.collision.vehicle = true;
        vehicle.state.collision.body.surfaceResponse = 1;
        ResetSimulation(vehicle, scene, position, kIdentityBasis);
        return vehicle;
    }
}

int main() {
    try {
        {
            std::array<RaceOrderVehicle,3> vehicles{{{5,10,-1},{5,10,-1},{2,20,-1}}};
            std::array<unsigned,3> roadOrder{0,1,2}, progressOrder{1,0,2};
            UpdateRaceVehicleOrder(vehicles,roadOrder,progressOrder,true);
            Require(roadOrder == std::array<unsigned,3>{1,0,2} &&
                    progressOrder == std::array<unsigned,3>{1,0,2} && vehicles[1].roadOrderIndex == 0,
                    "reverse road ordering must reverse ties without reversing progress ordering");
            UpdateRaceVehicleOrder(vehicles,roadOrder,progressOrder,true);
            Require(roadOrder == std::array<unsigned,3>{0,1,2} && vehicles[0].roadOrderIndex == 0,
                    "persistent equal-row cars must exchange order on successive reverse updates");
            auto const previous = roadOrder;
            progressOrder = {0,0,2};
            bool rejected = false;
            try { UpdateRaceVehicleOrder(vehicles,roadOrder,progressOrder,false); }
            catch (std::invalid_argument const &) { rejected = true; }
            Require(rejected && roadOrder == previous, "invalid permutations must be rejected before mutation");
        }
        auto road = StraightRoad();
        for (auto &row : road.rows) {
            row.leftLaneWidth = row.rightLaneWidth = 4;
            row.leftLaneCount = row.rightLaneCount = 1;
            row.laneMask = 0xffff;
        }
        {
            auto adapted=TestVehicle(road,{0,2,0});
            auto &body=adapted.state.collision.body;
            body.basis={0,0,-1,0,1,0,1,0,0}; body.velocity={30,2,-4}; body.angularVelocity={1,3,2};
            adapted.state.road.handlingFrame=body.basis;
            AIDriverCaches caches; caches.physical.blendSurfaceGrip=true;
            UpdateAIDriverCaches(caches,adapted,road,false);
            Require(caches.physical.signedRoadSpeed==-4 && caches.physical.roadSpeed==4 &&
                    caches.physical.vehicleHeading==256 && caches.laneRadius==body.half.z && caches.facingAgainstRace,
                    "driver caches use contact speed, handling heading and projected body extent independently");
            Require(caches.physical.blendSurfaceGrip,"driver cache update preserves unrelated surface-blend state");
            body.velocity={99,0,0};
            UpdateAIDriverCaches(caches,adapted,road,true,false);
            Require(caches.physical.signedRoadSpeed==-4 && caches.facingAgainstRace,
                    "inactive driver cache updates preserve their previous values");
            body.velocity={30,2,-4};
            adapted.state.preparedRoad.surface=2; adapted.state.preparedRoad.weather=0;
            adapted.state.damage.engine=.25f; adapted.state.damage.suspension={.1f,.2f,.3f,.4f};
            adapted.state.road.roadOffset=999;
            AIControllerParameters inputs; inputs.forces.driving.desiredSpeed=50;
            inputs.driving.recoveryUntilTick=77; inputs.targets.followProfile=true;
            SimulationContext context; context.tick=42;
            RefreshAIPhysicalInputs(inputs,adapted,context,{2,29,29,256,false});
            Require(inputs.forces.localLateralSpeed==4 && inputs.forces.driving.localForwardSpeed==30 &&
                    inputs.forces.driving.localYawVelocity==3 && inputs.forces.driving.lateralOffset==2,
                    "AI simulation adapter transforms live body motion and retains distinct driver caches");
            Require(inputs.forces.driving.acceleration.surfaceGrip==.75f &&
                    inputs.forces.driving.acceleration.engineDamage==.25f &&
                    inputs.forces.driving.acceleration.rearSuspensionDamage[0]==.3f &&
                    inputs.forces.driving.desiredSpeed==50 && inputs.driving.recoveryUntilTick==77 && inputs.targets.followProfile,
                    "AI physical refresh supplies force grip and damage without replacing race policy");
            ResetSimulation(adapted,road,{0,2,0},kIdentityBasis);
            RefreshAIPhysicalInputs(inputs,adapted,context,{0,0,0,0,false});
            Require(inputs.forces.driving.localForwardSpeed==0 && inputs.forces.localLateralSpeed==0 && inputs.vehicleHeading==0,
                    "post-recovery AI refresh replaces stale physical motion and heading");
        }
        Require(RecoveryPositionClear(road, 0, 2, 0, {}), "an available flat lane should accept a reset candidate");
        std::array<RecoveryOccupant,1> occupant{{{7,7,true,false}}};
        Require(!RecoveryPositionClear(road, 0, 2, 0, occupant),
                "a vehicle on the final row must exclude the adjacent first-row reset candidate");
        occupant[0].self = true;
        Require(RecoveryPositionClear(road, 0, 2, 0, occupant), "the resetting vehicle must not exclude itself");
        occupant[0].self = false;
        occupant[0].lane = 9;
        Require(RecoveryPositionClear(road, 0, 2, 0, occupant), "occupancy exclusion extends only one adjacent lane");
        RecoverySearchParameters search{false,true,{0,3,7},-7};
        auto selected = FindRecoveryPosition(road,0,search,{});
        Require(selected.row == 0 && selected.offset.x == 2 && selected.offset.y == 3 && selected.offset.z == 7 && selected.reversed,
                "recovery tries the right lane first and preserves first-row offsets");
        road.rows[0].laneMask = 0;
        selected = FindRecoveryPosition(road,0,search,{});
        Require(selected.row == 1 && selected.offset.y == 0 && selected.offset.z == 0,
                "later recovery rows discard the initial vertical and longitudinal offsets");
        search.reverseSearch = true;
        selected = FindRecoveryPosition(road,0,search,{});
        Require(selected.row == 7 && !selected.fallback, "reverse recovery search wraps to the final row");
        for (auto &row : road.rows) row.laneMask = 0;
        selected = FindRecoveryPosition(road,0,search,{});
        Require(selected.fallback && selected.row == 0 && selected.offset.x == -7,
                "failed recovery searches must return to the original row and configured fallback offset");
        for (auto &row : road.rows) row.laneMask = 0xffff;
        RoadBodyState placedBody;
        placedBody.half = {1,.5f,2};
        placedBody.shape = 1;
        placedBody.velocity = {1,2,3};
        RoadPreparationState placedRoad;
        RoadStepState placedStep;
        PlaceRecoveryBody(placedBody,placedRoad,placedStep,road,{0,{2,3,7},true,false},true,false,0);
        Require(placedBody.position.x == 2 && placedBody.position.y == .5f && placedBody.position.z == 7 && placedBody.clearance == 0,
                "reset placement must put the bottom of the body on the queried road plane");
        Require(placedBody.basis[0] == -1 && placedBody.basis[8] == -1 && placedStep.handlingFrame == placedBody.basis,
                "reverse placement must reverse both body and handling frames");
        Require(placedRoad.lastRoadPosition.y == 3 && placedRoad.contact.queryPosition.y == 3 && placedBody.velocity.y == 2,
                "placement preserves the original pre-clearance road cache and leaves motion to the reset callback");
        RoadBodyState overturned;
        overturned.normalInBody.y = 0;
        overturned.clearance = .5f;
        overturned.angularVelocity = {1,2,3};
        RolloverRecoveryConditions recovery;
        recovery.playerVehicle = recovery.hasRoadPolygon = true;
        recovery.throttle = 255;
        int recoveryCountdown = 0;
        Require(!UpdateRolloverRecovery(recoveryCountdown, overturned, recovery) && recoveryCountdown == 700,
                "an overturned player starts the original recovery countdown");
        for (unsigned tick = 1; tick <= 70; ++tick)
            Require(UpdateRolloverRecovery(recoveryCountdown, overturned, recovery) == (tick == 70),
                    "a stopped overturned player holding throttle must request recovery after 70 countdown ticks");
        Require(overturned.angularVelocity.x < 1 && recoveryCountdown == 0,
                "recovery damps rotation and consumes the timer without inventing a reset pose");
        recoveryCountdown = 20;
        overturned.normalInBody.y = .9f;
        overturned.planarSpeed = 2;
        Require(!UpdateRolloverRecovery(recoveryCountdown, overturned, recovery) && recoveryCountdown == 20,
                "the original upright threshold is one float above 0.9f");
        overturned.normalInBody.y = std::nextafter(.9f, 1.0f);
        Require(!UpdateRolloverRecovery(recoveryCountdown, overturned, recovery) && recoveryCountdown == 0,
                "upright grounded motion clears pending recovery at the original threshold");
        SimulationScene scene{road, {}, {}, {}};
        RoadPreparationState outside;
        outside.surfaceFlags = 0x80;
        PrepareRoad(outside, road, {1000, .5f, 0}, true, false, 0);
        Require(outside.contact.polygon == -1 && outside.surfaceFlags == 1,
                "off-road queries must clear the wall callback gate with the original default surface");
        auto car = TestVehicle(road, {0, .5f, 0});
        std::array<SimulationVehicle *,1> cars{&car};
        OriginalRandom random;
        SimulationContext context;
        car.command = {255, 0, 2, 0, false};
        for (; context.tick < 256; ++context.tick) StepSimulation(cars, scene, context, random);
        auto const accelerated = car.state.collision.body;
        Require(accelerated.position.z > 5 && accelerated.velocity.z > 2,
                "driver throttle must move the original body through the complete simulation");
        Require(std::abs(accelerated.position.y - .5f) < .2f && car.state.road.landing.airborneTicks == 0,
                "a driven car must remain supported by the road");
        car.command.throttle = 0;
        car.command.brake = 255;
        for (; context.tick < 384; ++context.tick) StepSimulation(cars, scene, context, random);
        Require(std::abs(car.state.collision.body.velocity.z) < accelerated.velocity.z * .5f,
                "braking must decelerate the same persistent body");

        auto aiCar = TestVehicle(road, {0,.5f,0});
        auto fallbackCar = TestVehicle(road, {40,.5f,0});
        aiCar.parameters.road.playerVehicle = false;
        fallbackCar.command = {255,0,2,0,false};
        std::array<SimulationVehicle *,2> mixedCars{&aiCar,&fallbackCar};
        SimulationContext aiContext;
        SimulationCallbacks aiCallbacks;
        AILaunchRandom aiRandom{1,257};
        unsigned driverCalls=0, handlingCalls=0;
        aiCallbacks.driver = [&](SimulationVehicle const &vehicle, SimulationContext const &) {
            ++driverCalls;
            return vehicle.command;
        };
        aiCallbacks.handling = [&](SimulationVehicle const &vehicle, RoadScene const &aiRoad,
                                   SimulationContext const &tick, VehicleHandlingState &handling) {
            if (&vehicle != &aiCar) return false;
            ++handlingCalls;
            Require(driverCalls==handlingCalls*2,"all driver decisions must precede AI handling");
            auto const &body=vehicle.state.collision.body;
            Require(handling.input.velocity.z==body.velocity.z,"custom handling receives the road-updated body velocity");
            auto const &frame=vehicle.state.preparedRoad.frame.basis;
            AIHandlingPreparation preparation;
            preparation.raceRunning=tick.raceRunning;
            preparation.airborne=vehicle.state.road.landing.airborneTicks!=0;
            preparation.roadAlignment=body.normalInBody.y;
            preparation.clearance=body.clearance; preparation.idleRPM=800;
            if (PrepareAIHandling(handling,preparation,body.basis,frame)!=AIHandlingDispatch::Local) return true;
            AIRecoveryParameters forces;
            forces.driving.acceleration.accelerationBySpeed.fill(10);
            forces.driving.acceleration.maximumSpeed=90;
            forces.driving.acceleration.roadSpeed=std::abs(handling.localVelocity.z);
            forces.driving.acceleration.raceMode=1;
            forces.driving.desiredSpeed=40;
            forces.driving.signedRoadSpeed=handling.localVelocity.z;
            forces.driving.planarSpeed=body.planarSpeed;
            forces.driving.brakeStrength=20;
            (void)StepAIDriving(handling,forces,{},aiRoad.rows.at(vehicle.state.preparedRoad.contact.row),body.basis,frame,aiRandom);
            return true;
        };
        for (;aiContext.tick<256;++aiContext.tick) StepSimulation(mixedCars,scene,aiContext,random,aiCallbacks);
        Require(handlingCalls==128 && driverCalls==256,"AI handling follows the 32 Hz priority within the 64 Hz simulation");
        Require(aiCar.state.collision.body.position.z>5 && aiCar.state.collision.body.velocity.z>2,
                "original AI forces must move the persistent simulation body without player throttle");
        Require(fallbackCar.state.collision.body.position.z>5,"declined custom handling must retain player physics for other vehicles");

        {
            auto raceRoad = StraightRoad(64);
            for (auto &row : raceRoad.rows) {
                row.leftLaneWidth = row.rightLaneWidth = 4;
                row.leftLaneCount = row.rightLaneCount = 1;
                row.laneMask = 0xffff;
            }
            SimulationScene raceScene{raceRoad,{},{},{}};
            auto opponent = TestVehicle(raceRoad,{0,.5f,0});
            auto player = TestVehicle(raceRoad,{40,.5f,0});
            opponent.parameters.road.playerVehicle = false;
            player.command = {255,0,2,0,false};
            opponent.state.collision.id = 1;
            player.state.collision.id = 2;
            AIControllerParameters setup;
            setup.gears = {7,800,8000,4,{-150,0,150,110,80,60,45,0},0,0,90};
            setup.preparation.idleRPM = 800;
            setup.forces.driving.acceleration.accelerationBySpeed.fill(10);
            setup.forces.driving.acceleration.maximumSpeed = 90;
            setup.forces.driving.acceleration.raceMode = 1;
            setup.forces.driving.brakeStrength = 20;
            setup.forces.driving.lateralGripMultiplier = 3.5f;
            setup.forces.driving.understeerGradient = 1;
            setup.driving.turningCircleRadius = 11;
            AIRaceDecisionParameters policy;
            policy.fieldSize = policy.racerCount = 2;
            policy.speed.performanceSpeed = 90;
            AIRaceProfile profile;
            profile.offsets.resize(64);
            profile.lanes.assign(64,0x70);
            profile.speeds.assign(32,40);
            AIRaceSimulation race(profile,profile,{1,257});
            auto const driver = race.Register(opponent,setup,policy);
            race.Register(player);
            auto callbacks = race.Callbacks();
            unsigned decisions = 0;
            race.decide = [&](auto const &road, auto const &profile, auto const &parameters, auto vehicles,
                              auto placed, auto moving, auto physical) {
                ++decisions;
                Require(parameters.speed.profileSpeed==40 && vehicles.size()==2,
                        "the race must supply track speed bytes and the complete traffic snapshot");
                return DecideAIRace(road,profile,parameters,vehicles,placed,moving,physical);
            };
            std::array<SimulationVehicle *,2> vehicles{&opponent,&player};
            SimulationContext clock;
            for (;clock.tick<256;++clock.tick) StepSimulation(vehicles,raceScene,clock,random,callbacks);
            Require(decisions==128 && opponent.command.throttle==0 &&
                    opponent.state.collision.body.position.z>5 && opponent.state.collision.body.velocity.z>2,
                    "assembled race decisions and handling must drive a persistent body at 32 Hz without player input");
            Require(player.state.collision.body.position.z>5,
                    "race ownership must leave player vehicles on their original handling path");
            Require(race.Driver(driver).handling->forces.vehicleIndex==0,
                    "AI registration indices must not inherit collision IDs with their null sentinel");
            // Replace decisions while preserving physical/controller ownership.
            race.decide = [](auto const &, auto const &, auto const &, auto, auto, auto, auto) {
                AIRaceDecision stopped;
                stopped.lane.footprint.center = stopped.lane.selectedLane = 7;
                return stopped;
            };
            float const previousSpeed = opponent.state.collision.body.velocity.z;
            for (;clock.tick<384;++clock.tick) StepSimulation(vehicles,raceScene,clock,random,callbacks);
            Require(std::abs(opponent.state.collision.body.velocity.z)<previousSpeed,
                    "a replacement decision policy must affect the same original physical controller");
        }

        // Keep this baseline settling test undamaged. A hard landing now
        // changes suspension response; damage is exercised separately below.
        car.parameters.handling.vehicle.powertrain.raceMode = 1;
        ResetSimulation(car, road, {0, 4, 0}, kIdentityBasis);
        for (context.tick = 0; context.tick < 1024; ++context.tick) StepSimulation(cars, scene, context, random);
        Require(std::isfinite(car.state.collision.body.position.y) && car.state.collision.body.position.y < 1 &&
                    car.state.road.landing.airborneTicks == 0,
                "an airborne spawn must fall and settle through original road response");
        car.parameters.handling.vehicle.powertrain.raceMode = 0;

        ResetSimulation(car, road, {0, .5f, 0}, kIdentityBasis);
        car.state.collision.body.velocity = {0, 0, 8};
        car.state.collision.body.angularVelocity = {0, .25f, 0};
        context.tick = 1;
        context.raceStartTick = 10;
        StepSimulation(cars, scene, context, random);
        Require(car.state.collision.body.position.z == .125f && car.state.collision.body.basis == kIdentityBasis,
                "position advances before race start while orientation remains gated");
        car.state.collisionStep.active = false;
        StepSimulation(cars, scene, context, random);
        Require(car.state.collision.body.position.z == .125f, "inactive bodies must not integrate position");

        auto first = TestVehicle(road, {-.75f, .5f, 0});
        auto second = TestVehicle(road, {.75f, .5f, 0});
        first.state.collision.id = 1;
        second.state.collision.id = 2;
        first.state.collision.body.velocity.x = 5;
        second.state.collision.body.velocity.x = -5;
        std::array<SimulationVehicle *,2> pair{&first, &second};
        unsigned controls = 0, impacts = 0, snapshots = 0;
        std::array<AIDriverCaches,2> driverCaches;
        first.state.lane = second.state.lane = -999;
        SimulationCallbacks callbacks;
        callbacks.prepareDrivers = [&](std::span<SimulationVehicle *const> vehicles, RoadScene const &roads,
                                       SimulationContext const &clock) {
            Require(controls == 0 && vehicles.size() == 2 && vehicles[0] == &first && vehicles[1] == &second,
                    "one shared snapshot must precede all drivers and preserve registration order");
            for (std::size_t index = 0; index < vehicles.size(); ++index) {
                auto const &vehicle = *vehicles[index];
                Require(vehicle.state.lane != -999, "all lane updates must finish before the shared snapshot");
                UpdateAIDriverCaches(driverCaches[index],vehicle,roads,clock.reversedRace,vehicle.state.collisionStep.active);
                Require(driverCaches[index].lane == vehicle.state.lane,
                        "driver snapshot and recovery must use the same freshly prepared road frame");
            }
            ++snapshots;
        };
        callbacks.driver = [&](SimulationVehicle const &vehicle, SimulationContext const &) {
            Require(snapshots == 1, "each driver must see the completed shared snapshot");
            ++controls;
            return vehicle.command;
        };
        callbacks.collision = [&](SimulationVehicle const &, RoadCollisionEvent const &event, CollisionStepResult const &) {
            Require(controls == 2, "all controllers must run before either car's collision events");
            if (event.otherObject != 0 && event.impact != 0) ++impacts;
        };
        context = {};
        StepSimulation(pair, scene, context, random, callbacks);
        Require(impacts == 2, "pair collision events must reach both vehicles before event clearing");
        Require(first.state.collision.event.impact == 0 && second.state.collision.event.impact == 0,
                "consumed collision events must not leak into the next handling tick");
        context.tick = 1;
        StepSimulation(pair, scene, context, random, callbacks);
        Require(controls == 2 && snapshots == 1, "controllers and snapshots run at 32 Hz, not on the intervening motion tick");
        SceneryAnimation animation;
        animation.frames = {{{0,0,0}, {0,0,0,16384}}, {{65536,0,0}, {0,0,0,16384}}, {{0,0,0}, {0,0,0,16384}}};
        animation.delay = 4;
        animation.half = {1,2,3};
        animation.collidable = true;
        AnimatedScenery scenery({animation});
        Require(scenery.Objects()[0].velocity.x == 0, "reset scenery must have no velocity");
        scenery.Advance(0);
        scenery.Advance(1);
        Require(scenery.Objects()[0].position.x == .25f && scenery.Objects()[0].velocity.x == 16,
                "scenery velocity must use the change over one 64 Hz tick");
        for (int tick = 2; tick <= 8; ++tick) scenery.Advance(tick);
        Require(scenery.Objects()[0].position.x == 0 && scenery.Objects()[0].velocity.x == -16,
                "animation loop must close without an extra last-to-first interval");
        scenery.Reset();
        Require(scenery.Objects()[0].position.x == 0 && scenery.Objects()[0].velocity.x == 0 &&
                scenery.Objects()[0].half.y == 2 && scenery.Objects()[0].collidable,
                "reset must restore animation pose and preserve collision geometry");
        VehicleHandlingState resetHandling;
        resetHandling.input.direction.requestedGear = 7;
        resetHandling.input.direction.reversePedals = true;
        resetHandling.input.gears = {7,6,true,12};
        resetHandling.powertrain.gears = resetHandling.input.gears;
        resetHandling.powertrain.rpm = 5100;
        resetHandling.powertrain.engineDamage = .25f;
        resetHandling.powertrain.wheelspin = 9;
        resetHandling.input.velocity = {1,2,3};
        resetHandling.acceleration = {4,5,6};
        resetHandling.localVelocity = resetHandling.input.direction.localVelocity = {7,8,9};
        resetHandling.tires = {2,3,4,5};
        ResetVehicleHandling(resetHandling);
        Require(resetHandling.input.gears.gear == 2 && resetHandling.powertrain.gears.gear == 2 &&
                resetHandling.input.direction.gear == 2 && resetHandling.input.direction.requestedGear == 2 &&
                !resetHandling.input.direction.reversePedals && resetHandling.localVelocity.z == 0 &&
                resetHandling.input.direction.localVelocity.z == 0 && resetHandling.powertrain.wheelspin == 0 &&
                resetHandling.tires.frontSlip == 0 && resetHandling.tires.rearSlip == 0,
                "handling recovery must synchronize gear and local velocity copies");
        Require(resetHandling.input.gears.previousGear == 6 && resetHandling.input.gears.shiftTicks == 12 &&
                resetHandling.powertrain.rpm == 5100 && resetHandling.powertrain.engineDamage == .25f &&
                resetHandling.input.velocity.z == 3 && resetHandling.acceleration.z == 6 &&
                resetHandling.tires.handbrakeTicks == 4 && resetHandling.tires.slipCounter == 5,
                "handling recovery must preserve shift history, RPM, damage and caller-owned motion");
        auto recoveryVehicle = TestVehicle(scene.road, {0,.5f,0});
        auto &recoveryState = recoveryVehicle.state;
        recoveryState.preparedRoad.contact.row = 0;
        recoveryState.raceProgress = {7,2,0,23};
        recoveryState.handling = resetHandling;
        recoveryState.collision.body.velocity = {1,2,3};
        recoveryState.collision.body.angularVelocity = {4,5,6};
        recoveryState.collision.event.impact = 10;
        recoveryState.road.landing.collision.impact = 10;
        recoveryState.road.oscillation = {.25f,10,.5f,20};
        recoveryState.road.leftRoad = true;
        recoveryState.tireDisableTicks = 60;
        recoveryState.collisionStep.cooldown = 64;
        ResetRecoveryMotion(recoveryState,scene.road,false);
        Require(recoveryState.collision.body.angularVelocity.z == 0 &&
                recoveryState.handling.input.angularVelocity.z == 0 && recoveryState.handling.acceleration.z == 0 &&
                recoveryState.collision.event.impact == 0 && recoveryState.road.landing.collision.impact == 0 &&
                recoveryState.collisionStep.cooldown == 0 && recoveryState.tireDisableTicks == 0 &&
                recoveryState.road.landing.airborneTicks == 1 && recoveryState.collision.airborne &&
                !recoveryState.road.leftRoad,
                "recovery must clear physical caches and synchronize airborne state");
        Require(recoveryState.road.oscillation.pitchTicks == 0 && recoveryState.road.oscillation.rollTicks == 0 &&
                recoveryState.road.oscillation.pitchAmplitude == .25f && recoveryState.road.oscillation.rollAmplitude == .5f &&
                recoveryState.collision.body.velocity.z == 3 && recoveryState.handling.powertrain.rpm == 5100 &&
                recoveryState.handling.powertrain.engineDamage == .25f,
                "recovery must retain amplitudes, caller-owned velocity, RPM and damage");
        Require(recoveryState.raceProgress.completedLaps == 3 && recoveryState.raceProgress.totalRowsTravelled == 24,
                "recovery placement across the start line must update original lap progress");
        UpdateLapCrossing(recoveryState.raceProgress,7,8,false);
        UpdateLapCrossing(recoveryState.raceProgress,0,8,false);
        Require(recoveryState.raceProgress.completedLaps == 3 && recoveryState.raceProgress.reverseCrossings == 0,
                "backward then forward line crossing must not award another lap");
        auto mirroredCar=TestVehicle(scene.road,{0,.5f,0});
        auto followedCar=TestVehicle(scene.road,{2,.75f,1000});
        followedCar.state.collision.body.velocity={1,2,3};
        followedCar.state.collision.body.angularVelocity={4,5,6};
        followedCar.state.raceProgress={1,3,2,42};
        followedCar.state.handling.input.direction.brakeInput=93;
        mirroredCar.state.handling.localVelocity={7,8,9};
        mirroredCar.state.damage.engine=.4f;
        auto const oldRoadFrame=mirroredCar.state.preparedRoad.frame.basis;
        MirrorSimulation(mirroredCar.state,nullptr);
        Require(mirroredCar.state.collision.body.position.x==0,"missing mirror target leaves pose unchanged");
        MirrorSimulation(mirroredCar.state,&followedCar.state);
        Require(mirroredCar.state.collision.body.position.x==2 &&
                mirroredCar.state.handling.input.velocity.z==3 && mirroredCar.state.handling.input.angularVelocity.y==5 &&
                mirroredCar.state.handling.input.direction.brakeInput==93 && mirroredCar.state.raceProgress.totalRowsTravelled==42,
                "mirrored AI synchronizes world motion, brake and ordering progress");
        Require(mirroredCar.state.preparedRoad.contact.polygon==-1 &&
                mirroredCar.state.preparedRoad.contact.queryPosition.z==0 && mirroredCar.state.preparedRoad.frame.basis==oldRoadFrame &&
                mirroredCar.state.handling.localVelocity.z==9 && mirroredCar.state.damage.engine==.4f &&
                mirroredCar.state.raceProgress.previousRow==0,
                "mirror invalidates only the road query, retaining local handling, damage and previous-row caches");
        followedCar.state.collision.body.position.y=10;
        SimulationCallbacks mirrorCallbacks;
        bool mirrorDispatched=false;
        mirrorCallbacks.handling=[&](SimulationVehicle &vehicle,RoadScene const &roads,
                                      SimulationContext const &,VehicleHandlingState &handling) {
            AIControllerState controller;
            AIControllerParameters parameters;
            parameters.preparation.raceRunning=true;
            parameters.preparation.mirrorVehicle=true;
            AILaunchRandom launch;
            auto const action=StepAIController(controller,handling,roads,parameters,{},
                vehicle.state.collision.body.basis,vehicle.state.preparedRoad.frame.basis,launch);
            mirrorDispatched=action==AIControllerAction::MirrorVehicle;
            if (mirrorDispatched) MirrorSimulation(vehicle.state,&followedCar.state);
            return true;
        };
        std::array<SimulationVehicle *,1> mirrorVehicles{&mirroredCar};
        StepSimulation(mirrorVehicles,scene,SimulationContext{},random,mirrorCallbacks);
        Require(mirrorDispatched && mirroredCar.state.collision.body.velocity.z==3 &&
                mirroredCar.state.collision.body.position.z==1000+3.0f/64,
                "mirror action survives handling synchronization and advances at the 64 Hz motion priority");
        auto aiRecoveryCar = TestVehicle(scene.road,{0,.5f,0});
        aiRecoveryCar.state.recoveryRequests=9;
        aiRecoveryCar.state.collision.body.velocity={2,0,3};
        SimulationContext aiRecoveryContext;
        AIRecoveryConditions aiRecoveryConditions;
        Require(RecoverAISimulation(aiRecoveryCar,scene.road,aiRecoveryContext,aiRecoveryConditions,{}) &&
                aiRecoveryCar.state.tireDisableTicks==32 && aiRecoveryCar.state.collisionStep.cooldown==64 &&
                aiRecoveryCar.state.recoveryRequests==9 && aiRecoveryCar.state.collision.body.velocity.z==0,
                "AI can recover upright without player reset statistics, then disables tires");
        Require(!RecoverAISimulation(aiRecoveryCar,scene.road,aiRecoveryContext,aiRecoveryConditions,{}),
                "AI cannot recover again during tire disable");
        aiRecoveryCar.state.tireDisableTicks=0;
        aiRecoveryConditions.restrictedRace=true;
        aiRecoveryConditions.protectedFollowTarget=true;
        Require(!RecoverAISimulation(aiRecoveryCar,scene.road,aiRecoveryContext,aiRecoveryConditions,{}),
                "restricted race protects a followed controller from AI reset");
        aiRecoveryConditions.restrictedRace=false;
        aiRecoveryContext.raceRunning=false;
        Require(!RecoverAISimulation(aiRecoveryCar,scene.road,aiRecoveryContext,aiRecoveryConditions,{}),
                "AI recovery waits until the race is running");
        // The target is selected before placement. Continue force evaluation
        // afterward using the reset body's current motion and basis.
        auto controllerRoad=scene.road;
        controllerRoad.rows.resize(24,controllerRoad.rows.back());
        auto controllerCar=TestVehicle(controllerRoad,{0,.5f,0});
        AIControllerState controllerState;
        controllerState.targeting.offRoadTicks=1001;
        AIControllerParameters controllerParameters;
        controllerParameters.preparation.raceRunning=true;
        controllerParameters.targets.lane=14;
        controllerParameters.road.roadRight={1,0,0};
        controllerParameters.forces.driving.desiredSpeed=40;
        controllerParameters.forces.driving.acceleration.maximumSpeed=90;
        controllerParameters.forces.driving.acceleration.accelerationBySpeed.fill(10);
        controllerParameters.gears.gearCount=7;
        controllerParameters.gears.idleRPM=800;
        controllerParameters.gears.redlineRPM=8000;
        controllerParameters.gears.rpmPerSpeed={-150,0,150,110,80,60,45,0};
        AILaunchRandom controllerRandom;
        bool controllerRecovered=false;
        auto const controllerAction=StepAIController(controllerState,controllerCar.state.handling,controllerRoad,
            controllerParameters,{},controllerCar.state.collision.body.basis,
            controllerCar.state.preparedRoad.frame.basis,controllerRandom,[&](AIControllerParameters &parameters) {
                controllerRecovered=RecoverAISimulation(controllerCar,controllerRoad,SimulationContext{},AIRecoveryConditions{},{});
                parameters.road.row=controllerCar.state.preparedRoad.contact.row;
                parameters.road.position=controllerCar.state.collision.body.position;
                parameters.vehicleHeading=256; // Reset heading must not replace this tick's captured heading.
            });
        Require(controllerRecovered && controllerAction==AIControllerAction::Complete &&
                controllerCar.state.tireDisableTicks==32 && controllerState.heading.vehicleTurns==1 &&
                controllerCar.state.handling.input.velocity.z>0,
                "AI applies placement then continues driving using the heading captured before recovery");
        auto recoveryCar = TestVehicle(scene.road,{0,.5f,0});
        recoveryCar.state.collision.body.basis = {1,0,0,0,-1,0,0,0,-1};
        recoveryCar.state.collision.body.normalInBody.y = -1;
        recoveryCar.state.recoveryCountdown = 1;
        recoveryCar.command.gear = 2;
        std::array<SimulationVehicle *,1> recoveredCar{&recoveryCar};
        context = {};
        StepSimulation(recoveredCar,scene,context,random);
        Require(recoveryCar.state.recoveryRequests == 1 && recoveryCar.state.recoveryCountdown == 0 &&
                recoveryCar.state.collision.body.normalInBody.y == 1 &&
                recoveryCar.state.collision.body.velocity.z == 0 && recoveryCar.state.collision.body.position.y == 2 &&
                recoveryCar.state.collisionStep.cooldown == 64 && recoveryCar.state.road.landing.airborneTicks == 1,
                "live rollover recovery must place upright, lift, stop and apply cooldown in the effects pass");
        recoveryCar.command.throttle = 255;
        float maximumRecoveredSpeed = 0;
        for (context.tick=1;context.tick<512;++context.tick) {
            StepSimulation(recoveredCar,scene,context,random);
            maximumRecoveredSpeed = std::max(maximumRecoveredSpeed,std::abs(recoveryCar.state.collision.body.velocity.z));
        }
        Require(maximumRecoveredSpeed > 1 && recoveryCar.state.recoveryRequests == 1,
                "a recovered vehicle must land and accelerate without repeating recovery");
        auto gated = TestVehicle(scene.road,{0,.5f,0});
        context = {};
        gated.state.collision.body.angularVelocity.x = -2;
        Require(!RecoverSimulation(gated,scene.road,context,{}) && gated.state.recoveryRequests == 1,
                "negative angular velocity alone must retain the original no-placement gate");
        gated.state.collision.body.normalInBody.y = .75f;
        Require(RecoverSimulation(gated,scene.road,context,{}) && gated.state.recoveryRequests == 2,
                "alignment exactly .75 must enter placement");
        auto ceilingRoad = scene.road;
        for (auto &block:ceilingRoad.blocks) for (auto &polygon:block.polygons) polygon.flags |= 0x20;
        gated.state.collision.body.normalInBody.y = 0;
        Require(RecoverSimulation(gated,ceilingRoad,context,{}) && gated.state.collision.body.position.y == 1.25f,
                "recovery under a ceiling must halve the original lift");
        for (auto &row:ceilingRoad.rows) {
            row.forwardRecoveryOffset=2; row.reverseRecoveryOffset=-3; row.laneMask=0;
        }
        context.reversedRace = true;
        gated.state.collision.body.normalInBody.y = 0;
        Require(RecoverSimulation(gated,ceilingRoad,context,{}) && gated.state.collision.body.position.x == -3 &&
                gated.state.collision.body.basis[0] == -1 && gated.state.collision.body.basis[8] == -1,
                "reverse races must use reverse-profile fallback offsets and reverse placement");
        recoveryCar = TestVehicle(scene.road,{0,.5f,0});
        recoveryCar.state.collision.body.basis = {1,0,0,0,-1,0,0,0,-1};
        recoveryCar.state.collision.body.normalInBody.y = -1;
        recoveryCar.state.recoveryCountdown = 1;
        recoveryCar.parameters.disableAutomaticRecovery = true;
        context = {};
        StepSimulation(recoveredCar,scene,context,random);
        Require(recoveryCar.state.recoveryRequests == 0 && recoveryCar.state.recoveryCountdown == 700,
                "disabled automatic recovery must retain the original countdown restart");
        recoveryCar.state.collisionStep.active = false;
        context.tick = 2;
        StepSimulation(recoveredCar,scene,context,random);
        Require(recoveryCar.state.recoveryRequests == 1 && recoveryCar.state.recoveryCountdown == 0,
                "inactive vehicles with a pending countdown must take the original unconditional reset path");
        VehicleDamage damage;
        RoadBodyState damagedBody;
        RoadCollisionEvent impact{42,{-1,-1,2},{1,0,0},0x20000,0};
        ApplyCollisionDamage(damage,damagedBody,impact,{});
        Require(damage.suspension[0] == .2f && damage.wheels[0] > .23f && damage.wheels[0] < .25f &&
                damage.suspension[1] == 0 && damage.engine == 0 && damage.aerodynamics > 0,
                "a low front-left side impact must damage only that corner plus aerodynamics");
        auto const previousSuspension = damage.suspension;
        impact.impact = 1;
        ApplyCollisionDamage(damage,damagedBody,impact,{});
        Require(damage.suspension == previousSuspension,
                "small subsequent impacts below the current damage threshold must not accumulate");
        damage = {};
        impact = {42,{1,0,2},{0,0,-1},0x20000,0};
        ApplyCollisionDamage(damage,damagedBody,impact,{});
        Require(damage.engine > 0 && damage.wheels[1] == 0,
                "a frontal longitudinal impact must damage a front engine without lateral wheel damage");
        damage = {};
        ApplyCollisionDamage(damage,damagedBody,impact,{0,0,false,true,0});
        Require(damage.engine == 0,"the same frontal impact must spare a rear engine");
        damage = {};
        impact.flags = 0x10000;
        ApplyCollisionDamage(damage,damagedBody,impact,{});
        Require(damage.suspension[0] > 0 && damage.suspension[0] == damage.suspension[3] &&
                damage.wheels[0] == 0 && damage.engine == 0 && damage.aerodynamics == 0,
                "hard landing damage must affect suspension alone on all four corners");
        auto damagedVehicle = TestVehicle(scene.road,{0,.5f,0});
        std::array<SimulationVehicle *,1> damageCars{&damagedVehicle};
        SimulationCallbacks damageCallbacks;
        damageCallbacks.collision = [&](SimulationVehicle const &, RoadCollisionEvent const &, CollisionStepResult const &) {
            auto &state = damagedVehicle.state;
            auto const &position = state.collision.body.position;
            state.collision.event = {42,{position.x-1,position.y-1,position.z+2},{1,0,0},0x20000,0};
        };
        context = {};
        StepSimulation(damageCars,scene,context,random,damageCallbacks);
        Require(damagedVehicle.state.damage.suspension[0] == .2f && damagedVehicle.state.damage.wheels[0] > .23f &&
                damagedVehicle.state.collision.event.impact == 0,
                "the live effects pass must apply damage before clearing the collision event");
        auto const retainedDamage = damagedVehicle.state.damage;
        damagedVehicle.state.collision.body.normalInBody.y = 0;
        (void)RecoverSimulation(damagedVehicle,scene.road,context,{});
        Require(damagedVehicle.state.damage.suspension == retainedDamage.suspension &&
                damagedVehicle.state.damage.wheels == retainedDamage.wheels,
                "respawning must not repair collision damage");
        auto clockVehicle = TestVehicle(scene.road,{0,.5f,0});
        clockVehicle.state.collision.body.velocity.z = 64;
        std::array<SimulationVehicle *,1> clockCars{&clockVehicle};
        SimulationCallbacks clockCallbacks;
        int callbackStage{};
        float statisticsPosition{};
        clockCallbacks.statistics = [&](RoadScene const &, SimulationContext const &tickContext) {
            Require(callbackStage == 0 && tickContext.tick == 1, "statistics must run at the current simulation tick");
            statisticsPosition = clockVehicle.state.collision.body.position.z;
            callbackStage = 1;
        };
        clockCallbacks.finishTick = [&](SimulationContext const &tickContext) {
            Require(callbackStage == 1 && tickContext.tick == 1 &&
                    clockVehicle.state.collision.body.position.z > statisticsPosition,
                    "ranking callback must follow position integration and statistics");
            callbackStage = 2;
        };
        context = {}; context.tick = 1;
        StepSimulation(clockCars,scene,context,random,clockCallbacks);
        Require(callbackStage == 2, "race callbacks must run on 64 Hz ticks without a handling step");
        std::cout << "NFS4 simulation integration tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
