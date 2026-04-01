#include "AIHandlingController.h"
#include <bit>

namespace OpenNFS::NFS4 {
    namespace {
        constexpr float kMinimumBodyUp = .3f;
        constexpr float kLateralOffsetStep = .2f;
        constexpr float kHandlingSeconds = 1.0f / 32;
    }
    AIControllerAction StepAIController(AIControllerState &s, VehicleHandlingState &h,
        RoadScene const &scene, AIControllerParameters p, AIRoadProfile const &profile,
        Matrix3 const &bodyBasis, Matrix3 const &roadBasis, AILaunchRandom &random) {
        auto const dispatch = PrepareAIHandling(h,p.preparation,bodyBasis,roadBasis);
        if (dispatch == AIHandlingDispatch::None) return AIControllerAction::Complete;
        if (dispatch == AIHandlingDispatch::MirrorVehicle) return AIControllerAction::MirrorVehicle;
        // The original checks signed float bits at this gate.
        if (std::bit_cast<std::int32_t>(bodyBasis[4]) < std::bit_cast<std::int32_t>(kMinimumBodyUp)) {
            DampOverturnedMotion(h.input.velocity,h.input.angularVelocity,roadBasis,p.preparation.clearance,
                                 p.preparation.friction,p.preparation.airborne,p.preparation.disabled);
            return AIControllerAction::Complete;
        }
        auto &d = p.forces.driving;
        auto updateGears = [&] {
            AIGearState gears{h.input.gears.gear,h.input.direction.requestedGear,h.powertrain.rpm,s.gearShiftTicks};
            p.gears.desiredSpeed = d.desiredSpeed; p.gears.roadSpeed = d.acceleration.roadSpeed;
            p.gears.reversing = s.reverse.reversing; p.gears.elapsedTicks = 1;
            UpdateAIGears(gears,p.gears);
            h.input.gears.gear = gears.gear; h.input.direction.requestedGear = gears.requestedGear;
            h.powertrain.rpm = gears.rpm; s.gearShiftTicks = gears.shiftTicks;
        };
        if (p.stopped) {
            HoldStoppedAI(h,bodyBasis,p.preparation.airborne,p.preparation.roadAlignment,d.planarSpeed);
            updateGears();
            return AIControllerAction::Complete;
        }
        float profileOffset = 0;
        if (p.targets.followProfile && !profile.disabled) {
            if (profile.offsets.size()!=scene.rows.size())
                throw std::invalid_argument("NFS4 AI lateral profile must cover every road row");
            if (p.road.row >= scene.rows.size())
                throw std::out_of_range("NFS4 AI road row is outside the track");
            profileOffset = profile.offsets[p.road.row];
        }
        UpdateAILateralTarget(s.lateral,kLateralOffsetStep,p.targets.followProfile,profileOffset);
        updateGears(); // Gear choice precedes expiry of timed reverse.
        UpdateAIReverse(s.reverse,s.lateral.applied,p.driving.raceTick);
        p.road.roadSpeed = d.acceleration.roadSpeed; p.road.reversing = s.reverse.reversing;
        p.road.oppositeDirection = d.oppositeDirection; p.road.reversedRace = d.reversedRace;
        p.targets.forwardSpeed = h.localVelocity.z; p.targets.currentOffset = d.lateralOffset;
        p.targets.remote = p.preparation.remote;
        s.targeting.appliedOffset = s.lateral.applied;
        auto const target = ChooseAITarget(scene,p.road,s.targeting,p.targets,profile);
        s.lateral.applied = s.targeting.appliedOffset;
        if (target.direction) s.targetDirection = *target.direction;
        if (target.requestRecovery) return AIControllerAction::RecoverVehicle;
        if (!target.direction) return AIControllerAction::Complete;
        s.heading = CalculateAIHeading(p.vehicleHeading,s.targetDirection);
        d.headingError = s.heading.errorTurns; d.targetOffset = s.lateral.applied;
        d.lookaheadLateralSpeed = AILookaheadLateralSpeed(h.input.velocity,scene,p.road.row,d.oppositeDirection,d.reversedRace);
        p.driving.reversing = s.reverse.reversing;
        p.driving.remoteController = dispatch == AIHandlingDispatch::Remote;
        p.driving.seconds = kHandlingSeconds; p.driving.elapsedTicks = 1;
        (void)StepAIDriving(h,p.forces,p.driving,scene.rows.at(p.road.row),bodyBasis,roadBasis,random);
        return AIControllerAction::Complete;
    }
}
