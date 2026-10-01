#include "NFS3Handling.h"
#include "NFS3Powertrain.h"
#include "NFS3Dynamics.h"
#include "NFS3TireModel.h"
#include "NFS3Simulation.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
    void Require(bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    }
}

int main() {
    using namespace OpenNFS::NFS3;
    try {
        TorqueCurve curve{};
        for (std::size_t i = 0; i < curve.size(); ++i) curve[i] = static_cast<float>(i * 10);
        Require(TorqueAtRPM(curve, -100) == 0, "negative RPM clamp");
        Require(TorqueAtRPM(curve, 128) == 5, "256 RPM interpolation");
        Require(TorqueAtRPM(curve, 10240) == 400, "last torque sample");
        Require(TorqueAtRPM(curve, 20000) == 400, "upper RPM clamp");
        Require(SlipRatio(20, 5) == 0, "slip cutoff inclusive");
        Require(SlipRatio(20, -5) == 0, "reverse slip cutoff");
        Require(SlipRatio(2, -10) == -0.2f, "reverse slip sign");
        Require(DampHandbrakeVelocity(1, true, 1, Weather::Rain) == 1, "handbrake boundary");
        Require(DampHandbrakeVelocity(-0.5f, true, 1, Weather::Dry) == -0.25f, "neutral handbrake damping");
        Require(SteeringTurns(128, 0, 0, 24, false, false) == 0.1f, "steering units are turns");
        Require(SteeringTurns(128, 0, 0, 24, false, true) == 0, "airborne steering");
        Require(RampSteering(-8, 128, 18, 32) == 0, "steering reversal stops at zero");
        Require(RampSteering(0, 128, 18, 32) == 18, "steering ramp-in");

        InputParameters input{};
        input.brakeIncrease = {64, 32, 16, 8, 4, 2, 1, 1};
        input.brakeDecrease.fill(32);
        InputState state{};
        StepInputs(state, input, 255, 255, 128);
        Require(state.throttle == 16 && state.brake == 64 && state.steering == 16, "first input tick");
        StepInputs(state, input, 255, 255, 128);
        Require(state.brake == 80, "brake curve indexed by current pedal");
        StepInputs(state, input, 0, 0, -128);
        Require(state.throttle == 16 && state.brake == 48 && state.steering == 0, "input release/reversal");
        StepInputs(state, input, 255, 0, 128, false);
        Require(state.throttle == 32 && state.brake == 255 && state.normalizedBrake == 1.f,
                "pre-start allows throttle ramping but forces full brake");

        PowertrainParameters parameters{};
        parameters.mass = 1000;
        parameters.maximumVelocity = 80;
        parameters.gearCount = 4;
        parameters.minimumRPM = 1000;
        parameters.redlineRPM = 7000;
        parameters.velocityToRPM = {-200, 0, 200, 80};
        parameters.efficiency = {0.8f, 0, 0.9f, 1};
        parameters.torque.fill(300);
        parameters.shiftDelay = 6;
        auto const derived = PreparePowertrain(parameters);
        PowertrainState engine{};
        engine.rpm = 1000;
        PowertrainEnvironment environment{};
        environment.throttle = 1;
        Require(StepPowertrain(parameters, derived, engine, environment) == 0, "neutral has no traction");
        Require(engine.rpm == 1250, "neutral free-rev tick");
        engine.shiftTicks = 1;
        (void)StepPowertrain(parameters, derived, engine, environment);
        Require(engine.rpm == 1300, "original upshift RPM rises by 50");
        engine.gear = engine.previousGear = engine.requestedGear = 2;
        Require(SelectAutomaticGear(parameters, derived, engine, 32, 0, 1), "automatic upshift");
        Require(engine.gear == 3 && engine.previousGear == 2 && engine.shiftTicks == 6 && !engine.shiftedDown,
                "automatic upshift state");
        Require(SelectAutomaticGear(parameters, derived, engine, 10, 0, 0), "coasting automatic downshift");
        Require(engine.gear == 2 && engine.shiftedDown, "automatic downshift direction");

        engine = {};
        ApplyGearRequest(parameters, derived, engine, 0, true, 512);
        Require(engine.gear == 2 && engine.requestedGear == 2, "automatic race launch selects Drive");
        engine.gear = 3;
        engine.shiftTicks = 0;
        ApplyGearRequest(parameters, derived, engine, 40, true, 600);
        Require(engine.gear == 3 && engine.shiftTicks == 0, "Drive request preserves automatic forward gear");
        engine.requestedGear = 0;
        ApplyGearRequest(parameters, derived, engine, 0, true, 600);
        Require(engine.gear == 0 && !engine.shiftedDown, "automatic reverse request");
        engine = {};
        engine.gear = engine.requestedGear = 2;
        engine.rpm = 6500;
        environment.forwardVelocity = environment.signedPlanarSpeed = 32;
        (void)StepPowertrain(parameters, derived, engine, environment, true);
        Require(engine.gear == 3 && engine.shiftTicks == 6, "powertrain invokes automatic shift when grounded");
        ApplyGearRequest(parameters, derived, engine, 32, true, 600);
        Require(engine.gear == 3 && engine.shiftTicks == 5, "next input tick preserves shift and counts delay");

        MotionState motion{};
        MotionEnvironment motionEnvironment{};
        motion.velocity = {10, 0, 10};
        motion.localVelocity.z = 5;
        motionEnvironment.gear = 2;
        DampNearStop(motion, motionEnvironment);
        Require(motion.velocity.x == 10, "near-stop five-unit boundary excluded");
        motion.localVelocity.z = 4;
        DampNearStop(motion, motionEnvironment);
        Require(motion.velocity.x == 8, "near-stop damping");
        motionEnvironment.throttle = 0.5f;
        motionEnvironment.brake = 0.75f;
        motionEnvironment.steering = 65;
        StopBurnoutTranslation(motion, motionEnvironment);
        Require(motion.velocity.x == 0 && motion.localVelocity.z == 4, "burnout preserves stale local velocity");

        WheelForces wheel{};
        wheel.grip = 10;
        wheel.lateralForce = 30;
        wheel.longitudinalForce = 5;
        TireEnvironment tireEnvironment{};
        tireEnvironment.tireFactor = 1;
        tireEnvironment.gear = 2;
        tireEnvironment.roadGrip = 0.95f;
        tireEnvironment.throttle = 0.85f;
        tireEnvironment.rpm = tireEnvironment.redlineRPM = 7000;
        TireState tireState{};
        LimitWheelGrip(wheel, tireState, tireEnvironment);
        Require(wheel.lateralForce < 30 && wheel.longitudinalForce < 5, "inclusive rear grip and throttle thresholds");
        Require(HandbrakeLateralScale(0) == 1, "unaccumulated handbrake scale");
        Require(HandbrakeLateralScale(384) < HandbrakeLateralScale(1), "accumulated handbrake reduces lateral response");
        auto const body = PrepareBody(1000, {1, 0.5f, 2});
        Require(body.inverseYawInertia > 0 && body.rotationInertia > 2, "original body preparation");
        Vector3 position{0, 0.25f, 0};
        Require(BoxPlaneClearance(position, kIdentityBasis, {1, 0.5f, 2}, {}, {0, 1, 0}) == -0.25f, "box penetrates road");
        MotionState collision{};
        collision.velocity = {0, -10, 0};
        float const impact = ResolvePointContact(position, collision, kIdentityBasis, {0, -0.25f, 0}, {}, {0, 1, 0},
                                                 body.mass, body.inverseMass, body.rotationInertia);
        Require(position.y == 0.5f && impact > 0 && collision.velocity.y > -10, "road collision corrects penetration and velocity");
        Require(FixedMultiply(-1, 32768) == 0 && FixedMultiply(1, 32768) == 1, "fixed-point ties round toward positive infinity");
        auto roads = std::make_shared<std::vector<RoadRow>>(1);
        RoadPolygon flat;
        flat.vertices = {{{1000, 0, 1000}, {-1000, 0, 1000}, {-1000, 0, -1000}, {1000, 0, -1000}}};
        roads->front().polygons.push_back(flat);
        VehicleParameters vehicle{};
        vehicle.powertrain = parameters;
        vehicle.inputs = input;
        vehicle.inverseYawInertia = body.inverseYawInertia;
        vehicle.frontDriveRatio = 0;
        vehicle.maximumBrakingDeceleration = 12;
        vehicle.frontBrakeBias = vehicle.frontGripBias = 0.5f;
        vehicle.lateralGripMultiplier = 3.5f;
        vehicle.minimumSteeringAcceleration = 18;
        vehicle.turningCircleRadius = 11;
        vehicle.abs = true;
        auto stackedRoads = std::make_shared<std::vector<RoadRow>>(*roads);
        auto upperRoad = roads->front();
        upperRoad.center[1] = 10 * 65536;
        for (auto &polygon : upperRoad.polygons)
            for (auto &vertex : polygon.vertices) vertex.y = 10;
        stackedRoads->push_back(upperRoad);
        Simulation bridgeReset(vehicle, body, stackedRoads);
        bridgeReset.Reset({0, 10.5f, 0}, kIdentityBasis);
        Require(bridgeReset.Contact().row == 1, "reset on an overpass must seed the upper road");
        bridgeReset.Reset({0, .5f, 0}, kIdentityBasis);
        Require(bridgeReset.Contact().row == 0, "reset beneath an overpass must seed the lower road");
        Simulation countdown(vehicle, body, roads, true);
        countdown.Reset({0, .5f, 0}, kIdentityBasis);
        for (int tick = 0; tick < 512; ++tick) {
            Require(!countdown.RaceRunning(), "countdown remains before the driving boundary");
            countdown.Tick({255, 0, 0}, 2, false);
            Require(countdown.Position().x == 0 && countdown.Position().y == .5f && countdown.Position().z == 0,
                    "pre-start throttle cannot launch the car");
            Require(countdown.State().powertrain.gear == 1 && countdown.State().inputs.brake == 255,
                    "pre-start gear request waits and brakes remain applied");
        }
        Require(countdown.RaceRunning() && countdown.State().powertrain.rpm > vehicle.powertrain.minimumRPM,
                "engine revs during the countdown");
        countdown.Tick({255, 0, 0}, 2, false);
        Require(countdown.State().powertrain.gear == 2, "queued forward gear engages at GO");
        std::array<float, 3> weatherDistances{};
        for (unsigned condition = 0; condition < weatherDistances.size(); ++condition) {
            Simulation weatherSimulation(vehicle, body, roads);
            weatherSimulation.SetWeather(static_cast<Weather>(condition));
            weatherSimulation.Reset({0, .5f, 0}, kIdentityBasis);
            for (int tick = 0; tick < 320; ++tick) weatherSimulation.Tick({255, 0, 64}, 2, false);
            weatherDistances[condition] = weatherSimulation.Position().z;
            Require(std::isfinite(weatherDistances[condition]), "weather simulation remains finite");
        }
        Require(weatherDistances[0] != weatherDistances[1] && weatherDistances[1] != weatherDistances[2],
                "selected rain and snow reach the integrated handling model and survive reset");
        Simulation simulation(vehicle, body, roads);
        simulation.Reset({0, 0.5f, 0}, kIdentityBasis);
        Require(simulation.Contact().onPolygon, "real polygon query supplies flat-road contact");
        for (int tick = 0; tick < 320; ++tick) simulation.Tick({255, 0, 0}, 2, false);
        Require(simulation.Position().z > 5 && std::abs(simulation.Position().y - 0.5f) < 0.01f, "fixed ticks accelerate while staying on road");
        float const drivingSpeed = simulation.State().motion.velocity.z;
        for (int tick = 0; tick < 320; ++tick) simulation.Tick({0, 255, 0}, 2, false);
        Require(std::abs(simulation.State().motion.velocity.z) < drivingSpeed * 0.1f, "braking stops integrated car");
        simulation.Reset({0, 5, 0}, kIdentityBasis);
        for (int tick = 0; tick < 320; ++tick) simulation.Tick({}, 1, false);
        Require(!simulation.Airborne() && std::abs(BoxPlaneClearance(simulation.Position(), simulation.Basis(), body.halfExtents,
                                                                   {}, {0, 1, 0})) < 0.02f, "airborne reset lands and settles");
        Simulation second(vehicle, body, roads);
        simulation.Reset({0, .5f, -1.5f}, kIdentityBasis);
        second.Reset({0, .5f, 1.5f}, kIdentityBasis);
        auto firstCollision = simulation.CollisionState(), secondCollision = second.CollisionState();
        firstCollision.motion.velocity.z = 10;
        secondCollision.motion.velocity.z = -10;
        ResolveVehicleCollision(firstCollision, secondCollision);
        Require(secondCollision.position.z - firstCollision.position.z > 4, "two original car boxes separate");
        Require(firstCollision.impact > 0 && secondCollision.impact > 0 && firstCollision.motion.velocity.z < 10 &&
                secondCollision.motion.velocity.z > -10, "head-on impact transfers momentum to both cars");
        simulation.ApplyCollisionState(firstCollision);
        second.ApplyCollisionState(secondCollision);
        simulation.BeginTick({}, 1, false);
        second.BeginTick({}, 1, false);
        simulation.ResolveRoadCollisions();
        second.ResolveRoadCollisions();
        auto const beforeIntegration = simulation.Position();
        auto const collisionVelocity = simulation.State().motion.velocity;
        simulation.FinishTick();
        second.FinishTick();
        Require(simulation.Position().z == beforeIntegration.z + collisionVelocity.z / 64,
                "collision phase precedes position integration");
        firstCollision.position = secondCollision.position = {};
        ResolveVehicleCollision(firstCollision, secondCollision);
        Require(std::isfinite(firstCollision.position.z), "coincident bodies terminate bounded separation");
        TrackObstacle solid{{1.5f,0,0},1,0,std::make_shared<bool>(false)};
        position = {0,.5f,0};
        collision = {};
        collision.velocity = {20,0,0};
        Require(ResolveTrackObjects(position,collision,kIdentityBasis,body.halfExtents,body.mass,body.inverseMass,
                                    body.rotationInertia,false,0,20,{&solid,1}) > 0 && position.x < 0 && collision.velocity.x < 20,
                "solid track object corrects penetration and responds");
        auto breakable = solid;
        breakable.type = 2;
        position = {0,.5f,0};
        collision.velocity = {20,0,0};
        (void)ResolveTrackObjects(position,collision,kIdentityBasis,body.halfExtents,body.mass,body.inverseMass,
                                  body.rotationInertia,false,0,20,{&breakable,1});
        Require(*breakable.broken && position.x == 0 && collision.velocity.x == 20, "fast impact breaks object without solid response");
        collision.velocity = {1,0,0};
        (void)ResolveTrackObjects(position,collision,kIdentityBasis,body.halfExtents,body.mass,body.inverseMass,
                                  body.rotationInertia,false,0,1,{&breakable,1});
        Require(position.x == 0 && collision.velocity.x == 1, "broken object stays noncolliding at low speed");
        parameters.mass = 0;
        bool rejected = false;
        try { (void)PreparePowertrain(parameters); } catch (std::invalid_argument const &) { rejected = true; }
        Require(rejected, "invalid mass must be rejected");
        std::cout << "NFS3 handling boundary tests passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
