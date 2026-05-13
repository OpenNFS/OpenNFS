#include "NFS4Simulation.h"
#include "NFS4Recovery.h"
#include "../Shared/OriginalFloat.h"
#include <stdexcept>
#include <bit>

namespace OpenNFS::NFS4 {
    void MirrorSimulation(SimulationState &state, SimulationState const *target) {
        if (!target) return;
        auto &body = state.collision.body;
        auto const &followed = target->collision.body;
        body.position = followed.position;
        body.basis = followed.basis;
        body.angularVelocity = followed.angularVelocity;
        body.velocity = followed.velocity;
        state.handling.input.velocity = body.velocity;
        state.handling.input.angularVelocity = body.angularVelocity;
        state.raceProgress.completedLaps = target->raceProgress.completedLaps;
        state.raceProgress.reverseCrossings = target->raceProgress.reverseCrossings;
        // Original clears all 0x50 bytes before reading the target row. This
        // order also preserves its self-target behavior (the row becomes zero).
        state.preparedRoad.contact = {};
        auto &contact = state.preparedRoad.contact;
        contact.row = target->preparedRoad.contact.row;
        state.raceProgress.totalRowsTravelled = target->raceProgress.totalRowsTravelled;
        contact.block = contact.row / 8;
        state.handling.input.direction.brakeInput = target->handling.input.direction.brakeInput;
    }

    namespace {
        void PlaceRecoveredVehicle(SimulationVehicle &vehicle, RoadScene const &scene,
            SimulationContext const &context, std::span<RecoveryOccupant const> occupants) {
            auto &state = vehicle.state;
            auto &body = state.collision.body;
            auto const &initialRow = scene.rows.at(state.preparedRoad.contact.row);
            RecoverySearchParameters search;
            search.reverseSearch = context.reversedRace;
            search.reversePlacement = context.reversedRace != vehicle.parameters.oppositeRecoveryDirection;
            search.fallbackLateralOffset = context.reversedRace ? initialRow.reverseRecoveryOffset : initialRow.forwardRecoveryOffset;
            auto const placement = FindRecoveryPosition(scene,state.preparedRoad.contact.row,search,occupants);
            PlaceRecoveryBody(body,state.preparedRoad,state.road,scene,placement,state.collisionStep.active,
                              context.weatherEnabled,context.trackWeather);
            auto const &contact = state.preparedRoad.contact;
            auto const &row = scene.rows.at(contact.row);
            bool const polygonCeiling = contact.polygon >= 0 &&
                (scene.blocks.at(contact.block).polygons.at(contact.polygon).flags & 0x20) != 0;
            constexpr float kRecoveryLift = 1.5f;
            constexpr int kRecoveryCooldown = 64;
            body.position.y += HasCeiling(body.position,row,row.leftType,row.rightType,polygonCeiling) ?
                kRecoveryLift * .5f : kRecoveryLift;
            body.velocity = {};
            state.handling.input.velocity = {};
            ResetRecoveryMotion(state,scene,context.reversedRace);
            state.collisionStep.cooldown = state.recoveryEffectCooldown = kRecoveryCooldown;
        }
    }

    bool RecoverSimulation(SimulationVehicle &vehicle, RoadScene const &scene,
        SimulationContext const &context, std::span<RecoveryOccupant const> occupants) {
        auto &state = vehicle.state;
        auto &body = state.collision.body;
        ++state.recoveryRequests;
        auto bits = [](float value) { return std::bit_cast<std::int32_t>(value); };
        // Preserve the original signed-bit comparisons, including its one-sided
        // angular-velocity test (negative rotation alone does not request placement).
        if (bits(body.normalInBody.y) > bits(.75f) && bits(body.angularVelocity.x) < bits(1.0f) &&
            bits(body.angularVelocity.z) < bits(1.0f) && state.preparedRoad.surface != 0 &&
            state.preparedRoad.surface != 14 && state.road.landing.airborneTicks <= 5 &&
            bits(body.clearance) < bits(.6f)) return false;
        PlaceRecoveredVehicle(vehicle,scene,context,occupants);
        return true;
    }

    bool RecoverAISimulation(SimulationVehicle &vehicle, RoadScene const &scene,
        SimulationContext const &context, AIRecoveryConditions const &conditions,
        std::span<RecoveryOccupant const> occupants) {
        auto &state = vehicle.state;
        if (state.tireDisableTicks != 0 || conditions.stopped || !context.raceRunning) return false;
        if (conditions.restrictedRace && (conditions.protectedVehicle || conditions.protectedFollowTarget)) return false;
        PlaceRecoveredVehicle(vehicle,scene,context,occupants);
        constexpr int kAITireDisableTicks = 32;
        state.tireDisableTicks = kAITireDisableTicks;
        return true;
    }

    void ResetRecoveryMotion(SimulationState &state, RoadScene const &scene, bool reversed) {
        auto const row = state.preparedRoad.contact.row;
        state.collision.body.angularVelocity = {};
        state.handling.input.angularVelocity = {};
        state.handling.acceleration = {};
        state.tireDisableTicks = 0;
        state.lane = RoadLane(scene.rows.at(row), state.road.roadOffset);
        state.collision.event = {};
        state.collisionStep.cooldown = 0;
        state.recoveryEffectCooldown = 0;
        state.road.landing.collision = {};
        state.road.landing.airborneTicks = 1;
        state.collision.airborne = true;
        state.road.leftRoad = false;
        // Original reset clears countdowns but retains oscillation amplitudes.
        state.road.oscillation.pitchTicks = 0;
        state.road.oscillation.rollTicks = 0;
        state.handling.aerodynamicBalance = 0;
        ResetVehicleHandling(state.handling);
        state.road.lateralVelocity = state.road.forwardVelocity = state.road.slip = 0;
        state.road.wheelspin = false;
        state.road.landing.frontYawResponse = state.road.landing.rearYawResponse = 0;
        UpdateLapCrossing(state.raceProgress, int(row), int(scene.rows.size()), reversed);
        UpdateRaceProgress(state.raceProgress, int(row), int(scene.rows.size()), reversed);
    }

    namespace {
        Vector3 RoadNormal(RoadPreparationState const &road) {
            return {road.frame.basis[3], road.frame.basis[4], road.frame.basis[5]};
        }

        void AdvanceRoad(SimulationVehicle &vehicle, RoadScene const &scene,
                         SimulationContext const &context, OriginalRandom &random) {
            auto &state = vehicle.state;
            auto &body = state.collision.body;
            auto &road = state.road;
            auto &handling = state.handling;
            auto parameters = vehicle.parameters.road;
            parameters.active = state.collisionStep.active;
            parameters.raceStarted = static_cast<int>(context.tick) >= context.raceStartTick;
            parameters.landing.surface = state.preparedRoad.surface;
            parameters.aerodynamics.aerodynamicDamage = state.damage.aerodynamics;
            parameters.landing.suspensionDamage = state.damage.suspension;

            // These fields share storage in the original car. Keep the typed
            // stages synchronized without letting handling own the body pose.
            road.landing.collision = state.collision.event;
            road.landing.frontYawResponse = handling.tires.frontSlip;
            road.landing.rearYawResponse = handling.tires.rearSlip;
            road.lateralVelocity = handling.localVelocity.x;
            road.forwardVelocity = handling.localVelocity.z;
            road.slip = handling.slipRatio;
            road.wheelspin = handling.powertrain.wheelspin != 0;
            StepRoad(body, road, parameters, scene, state.preparedRoad.contact, state.preparedRoad.frame, random);
            state.collision.event = road.landing.collision;
            state.collision.airborne = road.landing.airborneTicks != 0;
            handling.tires.frontSlip = road.landing.frontYawResponse;
            handling.tires.rearSlip = road.landing.rearYawResponse;
            handling.localVelocity.x = road.lateralVelocity;
            handling.localVelocity.z = road.forwardVelocity;
            handling.slipRatio = road.slip;
            if (!road.wheelspin) handling.powertrain.wheelspin = 0;
        }

        void AdvanceHandling(SimulationVehicle &vehicle, RoadScene const &scene, SimulationContext const &context,
                             SimulationCallbacks const &callbacks) {
            auto &state = vehicle.state;
            auto &body = state.collision.body;
            auto parameters = vehicle.parameters.handling;
            auto &p = parameters.vehicle;
            p.suspensionDamage = state.damage.suspension;
            p.wheelDamage = state.damage.wheels;
            p.powertrain.aerodynamicDamage = p.grip.aerodynamicDamage = state.damage.aerodynamics;
            bool const airborne = state.road.landing.airborneTicks != 0;
            int const weather = state.preparedRoad.weather;
            parameters.roadFrame = state.preparedRoad.frame.basis;
            parameters.roadAlignment = body.normalInBody.y;
            parameters.clearance = body.clearance;
            parameters.disabled = state.collision.disabled;
            p.handlingFrame = state.road.handlingFrame;
            p.bodyMass = body.mass;
            p.inverseYawInertia = body.inertia.y == 0 ? 0 : 1.0f / body.inertia.y;
            p.input.direction.raceRunning = context.raceRunning;
            p.input.direction.raceTick = static_cast<int>(context.tick);
            p.input.direction.raceStartTick = context.raceStartTick;
            p.input.airborne = p.powertrain.airborne = p.grip.airborne = airborne;
            p.powertrain.weather = p.grip.weather = p.tires.weather = weather;
            p.tires.gripLoss = vehicle.parameters.weatherGripLoss.at(weather);
            p.tires.raceTick = static_cast<int>(context.tick);
            p.tires.planarSpeed = body.planarSpeed;
            p.disableTires = state.tireDisableTicks != 0;
            p.grip.bodySurface = state.preparedRoad.surface;
            p.grip.roadNormalY = state.preparedRoad.frame.basis[4];
            p.powertrain.damageAllowed = p.powertrain.damageAllowed && static_cast<int>(context.tick) > context.raceStartTick;
            for (unsigned wheel = 0; wheel < 4; ++wheel) {
                auto const &contact = state.wheelRoads[wheel];
                p.grip.wheelSurfaces[wheel] = contact.polygon < 0 ? -1 :
                    scene.blocks.at(contact.block).polygons.at(contact.polygon).flags & 31;
            }
            state.handling.input.velocity = body.velocity;
            state.handling.input.angularVelocity = body.angularVelocity;
            if (!callbacks.handling || !callbacks.handling(vehicle,scene,context,state.handling))
                StepPlayerHandling(state.handling, parameters);
            state.damage.engine = state.handling.powertrain.engineDamage;
            body.velocity = state.handling.input.velocity;
            body.angularVelocity = state.handling.input.angularVelocity;
        }
    }

    void UpdateWheelRoads(SimulationState &state, RoadScene const &scene) {
        constexpr float kProbePredictionSeconds = 1.0f / 48.0f;
        constexpr float kWheelWidthFraction = .75f;
        constexpr double kFrontLengthFraction = .45;
        constexpr float kRearLengthFraction = .5f;
        auto const &body = state.collision.body;
        Vector3 const predicted{
            body.velocity.x * kProbePredictionSeconds + body.position.x,
            body.velocity.y * kProbePredictionSeconds + body.position.y,
            body.velocity.z * kProbePredictionSeconds + body.position.z};
        float const x = body.half.x * kWheelWidthFraction;
        float const front = ClassicPhysics::MultiplyOriginalConstant(body.half.z, kFrontLengthFraction);
        float const rear = -body.half.z * kRearLengthFraction;
        std::array<Vector3,4> const local{{{-x, -body.half.y, front}, {x, -body.half.y, front},
                                         {x, -body.half.y, rear}, {-x, -body.half.y, rear}}};
        for (unsigned wheel = 0; wheel < 4; ++wheel) {
            auto point = Transform(local[wheel], body.basis);
            point.x += predicted.x;
            point.y += predicted.y;
            point.z += predicted.z;
            auto &contact = state.wheelRoads[wheel];
            // 0x00439830 resets each query to the vehicle's current row.
            contact = {};
            contact.row = state.preparedRoad.contact.row;
            contact.block = contact.row / 8;
            (void)QueryRoad(scene, point, contact);
            auto const frame = ContactFrame(scene, contact);
            float const height = RoadHeight(point, frame.basis, frame.point);
            state.wheelClearance[wheel] = height - point.y;
            point.y = height;
            contact.queryPosition = point;
        }
    }

    void ResetSimulation(SimulationVehicle &vehicle, RoadScene const &scene,
                         Vector3 const &position, Matrix3 const &basis, unsigned initialRow) {
        if (scene.rows.empty() || scene.blocks.empty() || initialRow >= scene.rows.size())
            throw std::invalid_argument("NFS4 simulation requires a valid road scene and initial row");
        auto collision = vehicle.state.collision;
        collision.body.position = position;
        collision.body.basis = basis;
        collision.body.velocity = {};
        collision.body.angularVelocity = {};
        collision.event = {};
        collision.airborne = false;
        vehicle.state = {};
        auto &state = vehicle.state;
        state.collision = collision;
        auto const &initialHandling = vehicle.parameters.handling.vehicle;
        state.damage.suspension = initialHandling.suspensionDamage;
        state.damage.wheels = initialHandling.wheelDamage;
        state.damage.aerodynamics = initialHandling.powertrain.aerodynamicDamage;
        state.preparedRoad.contact.row = initialRow;
        state.preparedRoad.contact.block = initialRow / 8;
        state.preparedRoad.lastRoadPosition = position;
        PrepareRoad(state.preparedRoad, scene, position, true, false, 0);
        state.preparedRoad.frame = ContactFrame(scene, state.preparedRoad.contact);
        auto const normal = RoadNormal(state.preparedRoad);
        auto &body = state.collision.body;
        body.normalInBody = RoadNormalInBody(basis, normal);
        body.clearance = RoadClearance(body, scene, state.preparedRoad.contact, state.preparedRoad.frame.point, normal);
        body.planarSpeed = 0;
        state.road.handlingFrame = HandlingFrame(basis, normal, body.normalInBody.y, vehicle.parameters.road.playerVehicle);
        state.road.roadHeight = RoadHeight(position, state.preparedRoad.frame.basis, state.preparedRoad.frame.point);
        state.road.wheelContacts = WheelContactPoints(body, state.road.handlingFrame, normal, state.road.roadHeight);
        state.handling.powertrain.rpm = vehicle.parameters.handling.vehicle.powertrain.idleRPM;
        state.handling.input.gears.gear = state.handling.input.gears.previousGear = 1;
        state.handling.input.direction.gear = state.handling.input.direction.requestedGear = 1;
        state.raceProgress.previousRow = int(state.preparedRoad.contact.row);
        vehicle.command = {};
        UpdateWheelRoads(state, scene);
    }

    void StepSimulation(std::span<SimulationVehicle *const> vehicles, SimulationScene const &scene,
                        SimulationContext const &context, OriginalRandom &random, SimulationCallbacks const &callbacks) {
        if ((context.tick & 1u) == 0) {
            // 0x00445560: all priority-6 preparations, then all priority-21
            // controllers, then each vehicle's road/handling pair at priority 30.
            for (auto *vehicle : vehicles) {
                auto &state = vehicle->state;
                PrepareRoad(state.preparedRoad, scene.road, state.collision.body.position,
                            state.collisionStep.active, context.weatherEnabled, context.trackWeather);
            }
            // 0x0044e150 is registered at priority 8, between road preparation
            // and controllers. Recovery uses these cached lanes, not +0x1a0's
            // separate road-response offset.
            for (auto *vehicle : vehicles) {
                auto &state = vehicle->state;
                if (!state.collisionStep.active) continue;
                auto const &row = scene.road.rows.at(state.preparedRoad.contact.row);
                auto const &position = state.collision.body.position;
                auto const &basis = state.preparedRoad.frame.basis;
                Vector3 const relative{position.x-row.position.x,position.y-row.position.y,position.z-row.position.z};
                float const lateral = (relative.x*basis[0]+relative.y*basis[1])+relative.z*basis[2];
                state.lane = RoadLane(row,lateral);
                if (state.preparedRoad.contact.rowChanged) {
                    UpdateLapCrossing(state.raceProgress,int(state.preparedRoad.contact.row),int(scene.road.rows.size()),context.reversedRace);
                    UpdateRaceProgress(state.raceProgress,int(state.preparedRoad.contact.row),int(scene.road.rows.size()),context.reversedRace);
                }
            }
            if (callbacks.prepareDrivers) callbacks.prepareDrivers(vehicles, scene.road, context);
            for (auto *vehicle : vehicles) {
                if (callbacks.driver) vehicle->command = callbacks.driver(*vehicle, context);
                auto &input = vehicle->state.handling.input;
                input.direction.throttleRequest = vehicle->command.throttle;
                input.direction.brakeRequest = vehicle->command.brake;
                input.direction.requestedGear = vehicle->command.gear;
                input.requestedSteering = vehicle->command.steering;
                input.handbrake = vehicle->command.handbrake;
            }
            for (auto *vehicle : vehicles) {
                AdvanceRoad(*vehicle, scene.road, context, random);
                AdvanceHandling(*vehicle, scene.road, context, callbacks);
            }
            BodyCollisionPass pairs;
            BodyPairContact pairContact;
            std::vector<CollisionStepResult> results;
            results.reserve(vehicles.size());
            for (auto *vehicle : vehicles) {
                auto &state = vehicle->state;
                unsigned const block = state.preparedRoad.contact.block;
                std::span<RoadsideObject const> roadside;
                if (block < scene.roadsideByBlock.size()) roadside = scene.roadsideByBlock[block];
                results.push_back(StepCollisions(state.collision, state.collisionStep, state.preparedRoad,
                    {scene.road, scene.objects, roadside}, pairs, pairContact, context.collisionFilter, scene.roadsideResponse));
            }
            // Physical parts of priority 50. Damage, sound and visual effects
            // can consume the impact before its original end-of-pass clearing.
            auto recover = [&](SimulationVehicle &vehicle) {
                std::vector<RecoveryOccupant> occupants;
                occupants.reserve(vehicles.size());
                for (auto const *other : vehicles)
                    occupants.push_back({other->state.preparedRoad.contact.row,other->state.lane,
                                         other->state.collisionStep.active,other == &vehicle});
                (void)RecoverSimulation(vehicle,scene.road,context,occupants);
            };
            for (std::size_t index = 0; index < vehicles.size(); ++index) {
                auto &vehicle = *vehicles[index];
                auto &state = vehicle.state;
                if (state.tireDisableTicks != 0) --state.tireDisableTicks;
                if (!state.collisionStep.active) {
                    if (state.recoveryCountdown > 0) {
                        state.recoveryCountdown = 0;
                        recover(vehicle);
                    }
                    state.tireDisableTicks = 0;
                    continue;
                }
                UpdateWheelRoads(state, scene.road);
                auto &body = state.collision.body;
                ApplyTakeoffRotation(body.angularVelocity, state.handling.localAngularVelocity, body.basis,
                    body.velocity, RoadNormal(state.preparedRoad), state.handling.acceleration,
                    state.road.leftRoad, state.collision.event.impact, vehicle.parameters.road.playerVehicle);
                if (callbacks.collision) callbacks.collision(vehicle, state.collision.event, results[index]);
                auto const &p = vehicle.parameters;
                auto const &contact = state.preparedRoad.contact;
                RolloverRecoveryConditions recovery;
                recovery.playerVehicle = p.road.playerVehicle;
                recovery.hasRoadPolygon = contact.polygon >= 0;
                recovery.polygonSurface = recovery.hasRoadPolygon ?
                    scene.road.blocks.at(contact.block).polygons.at(contact.polygon).flags & 31 : 1;
                recovery.bodySurface = state.preparedRoad.surface;
                recovery.airborneTicks = state.road.landing.airborneTicks;
                recovery.throttle = state.handling.input.direction.throttleRequest;
                recovery.forceNetworkReset = p.forceNetworkRecovery;
                recovery.disableAutomaticReset = p.disableAutomaticRecovery;
                recovery.remoteResetSuppressed = p.suppressRemoteRecovery;
                recovery.shortPlayerDelay = p.shortRecoveryDelay;
                if (UpdateRolloverRecovery(state.recoveryCountdown,body,recovery)) recover(vehicle);
                ApplyCollisionDamage(state.damage,body,state.collision.event,
                    {state.collisionStep.cooldown,p.handling.vehicle.powertrain.raceMode,p.scriptedAI,p.rearEngine,p.scriptState});
                state.handling.powertrain.engineDamage = state.damage.engine;
                state.collision.event.impact = 0;
                state.collision.event.otherObject = 0;
                state.collision.event.flags = 0;
            }
        }
        // The 64 Hz queue follows the entire 32 Hz queue, including collisions.
        if (callbacks.statistics) callbacks.statistics(scene.road, context);
        for (auto *vehicle : vehicles) {
            auto &state = vehicle->state;
            if (!state.collisionStep.active) continue;
            auto &body = state.collision.body;
            IntegratePosition(body.position, body.velocity);
            if (static_cast<int>(context.tick) >= context.raceStartTick) {
                IntegrateOrientation(body.basis, body.angularVelocity, state.accumulatedTurns, state.normalizationTicks, 64);
                body.normalInBody = RoadNormalInBody(body.basis, RoadNormal(state.preparedRoad));
            }
        }
        if (callbacks.finishTick) callbacks.finishTick(context);
    }
}
