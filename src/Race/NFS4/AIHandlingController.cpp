#include "AIHandlingController.h"
#include "AIRaceDecision.h"
#include <bit>

namespace OpenNFS::NFS4 {
    namespace {
        constexpr float kMinimumBodyUp = .3f;
        constexpr float kLateralOffsetStep = .2f;
        constexpr float kHandlingSeconds = 1.0f / 32;
    }
    void ApplyAIRaceDecision(AIRaceDecision const &decision, AIControllerState &controller,
                             AIControllerParameters &parameters) {
        controller.lateral.requested = decision.lane.lateralTarget;
        parameters.forces.driving.desiredSpeed = decision.lane.desiredSpeed;
        parameters.forces.driving.acceleration.speedMultiplier = decision.speedMultiplier;
        parameters.targets.lane = decision.lane.footprint.center;
        parameters.targets.specifiedRow = decision.specifiedRow;
        parameters.targets.followVehicle = decision.closeFollowing;
        parameters.targets.followProfile = decision.profileFollowing;
    }

    AIControllerAction StepAIController(AIControllerState &controller, VehicleHandlingState &handling,
        RoadScene const &scene, AIControllerParameters parameters, AIRoadProfile const &profile,
        Matrix3 const &bodyBasis, Matrix3 const &roadBasis, AILaunchRandom &random,
        AIRecoveryHandler const &recover) {
        auto const dispatch = PrepareAIHandling(handling,parameters.preparation,bodyBasis,roadBasis);
        if (dispatch == AIHandlingDispatch::None) return AIControllerAction::Complete;
        if (dispatch == AIHandlingDispatch::MirrorVehicle) return AIControllerAction::MirrorVehicle;
        // The original checks signed float bits at this gate.
        if (std::bit_cast<std::int32_t>(bodyBasis[4]) < std::bit_cast<std::int32_t>(kMinimumBodyUp)) {
            DampOverturnedMotion(handling.input.velocity,handling.input.angularVelocity,roadBasis,parameters.preparation.clearance,
                                 parameters.preparation.friction,parameters.preparation.airborne,parameters.preparation.disabled);
            return AIControllerAction::Complete;
        }
        auto &driving = parameters.forces.driving;
        auto updateGears = [&] {
            AIGearState gears{handling.input.gears.gear,handling.input.direction.requestedGear,handling.powertrain.rpm,controller.gearShiftTicks};
            parameters.gears.desiredSpeed = driving.desiredSpeed; parameters.gears.roadSpeed = driving.acceleration.roadSpeed;
            parameters.gears.reversing = controller.reverse.reversing; parameters.gears.elapsedTicks = 1;
            UpdateAIGears(gears,parameters.gears);
            handling.input.gears.gear = gears.gear; handling.input.direction.requestedGear = gears.requestedGear;
            handling.powertrain.rpm = gears.rpm; controller.gearShiftTicks = gears.shiftTicks;
        };
        if (parameters.stopped) {
            HoldStoppedAI(handling,bodyBasis,parameters.preparation.airborne,parameters.preparation.roadAlignment,driving.planarSpeed);
            updateGears();
            return AIControllerAction::Complete;
        }
        float profileOffset = 0;
        if (parameters.targets.followProfile && !profile.disabled) {
            if (profile.offsets.size()!=scene.rows.size())
                throw std::invalid_argument("NFS4 AI lateral profile must cover every road row");
            if (parameters.road.row >= scene.rows.size())
                throw std::out_of_range("NFS4 AI road row is outside the track");
            profileOffset = profile.offsets[parameters.road.row];
        }
        UpdateAILateralTarget(controller.lateral,kLateralOffsetStep,parameters.targets.followProfile,profileOffset);
        updateGears(); // Gear choice precedes expiry of timed reverse.
        UpdateAIReverse(controller.reverse,controller.lateral.applied,parameters.driving.raceTick);
        parameters.road.roadSpeed = driving.acceleration.roadSpeed; parameters.road.reversing = controller.reverse.reversing;
        parameters.road.oppositeDirection = driving.oppositeDirection; parameters.road.reversedRace = driving.reversedRace;
        parameters.targets.forwardSpeed = handling.localVelocity.z; parameters.targets.currentOffset = driving.lateralOffset;
        parameters.targets.remote = parameters.preparation.remote;
        controller.targeting.appliedOffset = controller.lateral.applied;
        auto const target = ChooseAITarget(scene,parameters.road,controller.targeting,parameters.targets,profile);
        controller.lateral.applied = controller.targeting.appliedOffset;
        if (target.direction) controller.targetDirection = *target.direction;
        int const headingBeforeRecovery = parameters.vehicleHeading;
        if (target.requestRecovery) {
            if (!recover) return AIControllerAction::RecoverVehicle;
            recover(parameters);
        }
        // The early attempts-exhausted branch in the executable reads an
        // uninitialized target. Keep its absence explicit rather than using
        // arbitrary stack bytes as a steering direction after recovery.
        if (!target.direction) return AIControllerAction::Complete;
        controller.heading = CalculateAIHeading(headingBeforeRecovery,controller.targetDirection);
        driving.headingError = controller.heading.errorTurns; driving.targetOffset = controller.lateral.applied;
        driving.lookaheadLateralSpeed = AILookaheadLateralSpeed(handling.input.velocity,scene,parameters.road.row,driving.oppositeDirection,driving.reversedRace);
        parameters.driving.reversing = controller.reverse.reversing;
        parameters.driving.remoteController = dispatch == AIHandlingDispatch::Remote;
        parameters.driving.seconds = kHandlingSeconds; parameters.driving.elapsedTicks = 1;
        (void)StepAIDriving(handling,parameters.forces,parameters.driving,scene.rows.at(parameters.road.row),bodyBasis,roadBasis,random);
        return AIControllerAction::Complete;
    }
}
