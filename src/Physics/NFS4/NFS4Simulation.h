#pragma once

#include "NFS4BodyCollision.h"
#include "NFS4Vehicle.h"
#include "NFS4Recovery.h"
#include "NFS4Damage.h"
#include "../../Race/NFS4/RaceProgress.h"

namespace OpenNFS::NFS4 {
    struct DriverCommand {
        std::uint8_t throttle{}, brake{}, gear{1}; // Reverse=0, neutral=1, first=2.
        int steering{}; // Original signed controller range, -128..127.
        bool handbrake{};
    };

    struct SimulationParameters {
        PlayerHandlingParameters handling{};
        RoadStepParameters road{};
        std::array<float,3> weatherGripLoss{};
        bool disableAutomaticRecovery{}, shortRecoveryDelay{}, suppressRemoteRecovery{};
        bool forceNetworkRecovery{}, oppositeRecoveryDirection{};
        bool rearEngine{}, scriptedAI{};
        int scriptState{};
    };

    struct SimulationState {
        CollisionBody collision{}; // Authoritative pose, motion and pending impact.
        CollisionStepState collisionStep{};
        RoadPreparationState preparedRoad{};
        RoadStepState road{};
        VehicleHandlingState handling{};
        VehicleDamage damage{};
        std::array<RoadContact,4> wheelRoads{};
        std::array<float,4> wheelClearance{}; // Road height minus predicted wheel height (original sign).
        float accumulatedTurns{};
        std::uint8_t normalizationTicks{64};
        int tireDisableTicks{};
        int lane{};
        RaceProgress raceProgress{};
        int recoveryCountdown{};
        std::uint32_t recoveryRequests{};
        int recoveryEffectCooldown{};
    };

    struct SimulationVehicle {
        SimulationParameters parameters{};
        SimulationState state{};
        DriverCommand command{};
    };

    struct SimulationContext {
        std::uint32_t tick{};
        int raceStartTick{};
        bool raceRunning{true}, weatherEnabled{};
        int trackWeather{};
        BodyCollisionFilter collisionFilter{};
        bool reversedRace{};
    };

    struct SimulationScene {
        RoadScene const &road;
        std::span<TrackCollisionObject const> objects;
        std::span<std::vector<RoadsideObject> const> roadsideByBlock;
        RoadsideResponseResolver roadsideResponse;
    };

    struct SimulationCallbacks {
        // Race statistics: priority 25 in the 64 Hz queue, before integration.
        std::function<void(RoadScene const &, SimulationContext const &)> statistics;
        // Ranking follows the completed tick. The supplied context still names
        // the tick just completed; the race observes tick+1 like the original.
        std::function<void(SimulationContext const &)> finishTick;
        // One shared race snapshot after all road/lap updates, before any
        // driver runs. The race may refresh its own caches and ranking here;
        // vehicle registration and physical state must remain unchanged.
        std::function<void(std::span<SimulationVehicle *const>, RoadScene const &,
                           SimulationContext const &)> prepareDrivers;
        // Called at the original driver-control priority. Human input or a
        // controller can supply player-style requests; original AI can update
        // its own persistent policy state here and supply handling below.
        std::function<DriverCommand(SimulationVehicle const &, SimulationContext const &)> driver;
        // Called after every vehicle has completed collision processing, before
        // pending events are cleared. Pair impacts can modify either vehicle.
        std::function<void(SimulationVehicle const &, RoadCollisionEvent const &, CollisionStepResult const &)> collision;
        // Runs after this vehicle's road response at the 32 Hz handling priority.
        // Input world velocities are synchronized from its body; output velocities
        // are copied back before collisions. Return true when handled, or false
        // without changing state to use player handling. Controllers own their
        // persistent AI/race state, independently of the physical body. The
        // mutable vehicle also permits original in-handling placement/reset;
        // such actions must synchronize handling velocities with the body.
        std::function<bool(SimulationVehicle &, RoadScene const &, SimulationContext const &,
                           VehicleHandlingState &)> handling;
    };

    // Spawn/reset preparation; does not run a simulation tick or consume random numbers.
    void ResetSimulation(SimulationVehicle &vehicle, RoadScene const &scene,
                         Vector3 const &position, Matrix3 const &basis, unsigned initialRow = 0);

    // Physical/handling and lap state from 0x00448680. Placement and velocity
    // clearing belong to the caller. AI notifications and visual-only caches
    // are outside this simulation state.
    void ResetRecoveryMotion(SimulationState &state, RoadScene const &scene, bool reversed);

    // 0x00448e60: gate, ordered search, placement, ceiling-dependent lift and
    // motion reset. Returns whether placement occurred; every request is counted.
    [[nodiscard]] bool RecoverSimulation(SimulationVehicle &vehicle, RoadScene const &scene,
        SimulationContext const &context, std::span<RecoveryOccupant const> occupants);

    struct AIRecoveryConditions {
        bool stopped{}, restrictedRace{}; // Original race-context value 3.
        // Resolved by the race: vehicle flag 0x01 and controller kind 2;
        // a protected follow target additionally requires own flag 0x20.
        bool protectedVehicle{}, protectedFollowTarget{};
    };
    // 0x00448fc0. Unlike player recovery, AI recovery has no rollover gate,
    // does not increment player reset statistics, and disables tires for 32 ticks.
    [[nodiscard]] bool RecoverAISimulation(SimulationVehicle &vehicle, RoadScene const &scene,
        SimulationContext const &context, AIRecoveryConditions const &conditions,
        std::span<RecoveryOccupant const> occupants);

    // 0x0040fa70. Copy a followed car's pose, world motion, lap counters,
    // progress and brake, then invalidate the road query. Other handling,
    // damage and road-response caches deliberately remain unchanged.
    // A missing target leaves the vehicle untouched.
    void MirrorSimulation(SimulationState &state, SimulationState const *target);

    // 0x00449960: predictive surface probes cached for the NEXT handling step.
    // These differ from the four road-response contact points.
    void UpdateWheelRoads(SimulationState &state, RoadScene const &scene);

    // One 1/64-second world tick, in registration order. The caller advances tick
    // and owns the shared random stream. Bodies must remain stable during callbacks.
    // Original damage is applied here; statistics and presentation remain separate.
    void StepSimulation(std::span<SimulationVehicle *const> vehicles, SimulationScene const &scene,
                        SimulationContext const &context, OriginalRandom &random,
                        SimulationCallbacks const &callbacks = {});
}
