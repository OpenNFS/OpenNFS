#include "NFS4AIDriving.h"
#include <cmath>
#include <bit>

namespace OpenNFS::NFS4 {
    AIHandlingDispatch PrepareAIHandling(VehicleHandlingState &s, AIHandlingPreparation const &p,
        Matrix3 const &bodyBasis, Matrix3 const &roadBasis) {
        constexpr double kMinimumRoadAlignment = .9;
        constexpr int kRPMDecay = 500;
        if (p.suspended) return AIHandlingDispatch::None;
        if (p.disabled || p.roadAlignment < kMinimumRoadAlignment) {
            s.powertrain.wheelspin = 0; s.slipRatio = 0;
            s.tires.frontSlip = s.tires.rearSlip = 0; s.tires.slipCounter = 0;
            s.powertrain.rpm = s.powertrain.rpm > p.idleRPM+kRPMDecay ? s.powertrain.rpm-kRPMDecay : p.idleRPM;
            DampOverturnedMotion(s.input.velocity,s.input.angularVelocity,roadBasis,p.clearance,p.friction,p.airborne,p.disabled);
            return AIHandlingDispatch::None;
        }
        s.motionState = 0; s.tires.slipCounter = 0; s.powertrain.wheelspin = 0;
        s.tires.frontSlip = s.tires.rearSlip = 0;
        if (!p.raceRunning) {
            s.input.velocity = {}; s.input.angularVelocity = {};
            return AIHandlingDispatch::None;
        }
        if (p.airborne) return AIHandlingDispatch::None;
        auto toLocal = [&](Vector3 const &v) {
            return Vector3{(v.x*bodyBasis[0]+v.y*bodyBasis[1])+v.z*bodyBasis[2],
                (v.x*bodyBasis[3]+v.y*bodyBasis[4])+v.z*bodyBasis[5],
                (v.x*bodyBasis[6]+v.y*bodyBasis[7])+v.z*bodyBasis[8]};
        };
        s.localVelocity = toLocal(s.input.velocity);
        s.localAngularVelocity = toLocal(s.input.angularVelocity);
        if (!p.remote) return p.mirrorVehicle ? AIHandlingDispatch::MirrorVehicle : AIHandlingDispatch::Local;
        return p.remoteState == 1 || p.remoteState == 4 || p.remoteState == 5 ? AIHandlingDispatch::Remote : AIHandlingDispatch::None;
    }

    AIDrivingMode SelectAIDrivingMode(AIRecoveryParameters const &p, AIDrivingContext const &context, RoadRow const &row) {
        constexpr float kHeadingErrorPerGrip = .04f, kSlidingSpeed = 2.5f, kLateralSpeedFraction = .5f;
        constexpr double kSlowRoadSpeed = 13.4109;
        auto const &d = p.driving;
        if (context.remoteController)
            return context.reversing || d.acceleration.roadSpeed < kSlowRoadSpeed ? AIDrivingMode::Slow : AIDrivingMode::Normal;
        if (context.reversing || d.localForwardSpeed < 0) return AIDrivingMode::Slow;
        if (!d.acceleration.remote) {
            bool const outside = d.lateralOffset < -(float(row.leftLaneCount)*row.leftLaneWidth) ||
                d.lateralOffset > float(row.rightLaneCount)*row.rightLaneWidth;
            bool const misaligned = std::abs(d.headingError) > d.acceleration.surfaceGrip*kHeadingErrorPerGrip;
            bool const sliding = d.planarSpeed > kSlidingSpeed &&
                std::abs(p.localLateralSpeed) > d.localForwardSpeed*kLateralSpeedFraction;
            if (outside || misaligned || sliding || context.raceTick < context.recoveryUntilTick)
                return context.raceTick < context.recoveryUntilTick ? AIDrivingMode::Recovery : AIDrivingMode::Sliding;
        }
        return d.acceleration.roadSpeed < kSlowRoadSpeed ? AIDrivingMode::Slow : AIDrivingMode::Normal;
    }

    AIDrivingMode StepAIDriving(VehicleHandlingState &state, AIRecoveryParameters p,
        AIDrivingContext const &context, RoadRow const &row, Matrix3 const &bodyBasis,
        Matrix3 const &roadBasis, AILaunchRandom &random) {
        p.driving.localForwardSpeed = state.localVelocity.z;
        p.driving.localYawVelocity = state.localAngularVelocity.y;
        p.localLateralSpeed = state.localVelocity.x;
        auto const mode = SelectAIDrivingMode(p,context,row);
        auto &brake = state.input.direction.brakeInput;
        AIMotionParameters motion;
        motion.seconds = context.seconds; motion.elapsedTicks = context.elapsedTicks;
        motion.headingError = p.driving.headingError; motion.preserveSteering = p.driving.acceleration.remote;
        if (mode == AIDrivingMode::Normal) {
            auto const force = NormalAIDrivingForces(brake,p.driving);
            state.acceleration = {};
            state.angularAcceleration = {0,force.yawAcceleration,0};
            state.tires.frontSlip = force.frontSlip; state.tires.rearSlip = force.rearSlip;
            motion.roadAcceleration = force.roadAcceleration;
            constexpr float kRemoteAccelerationTargetSpeed = std::bit_cast<float>(0x428f0cb3u);
            constexpr float kRemoteAccelerationMultiplier = 4;
            if (context.remoteController && p.driving.desiredSpeed == kRemoteAccelerationTargetSpeed)
                motion.roadAcceleration.z *= kRemoteAccelerationMultiplier;
        } else if (mode == AIDrivingMode::Slow) {
            auto const force = SlowAIDrivingForces(brake,p.driving,p.localLateralSpeed,context.reversing);
            state.acceleration = force.bodyAcceleration;
            state.angularAcceleration = {0,force.yawAcceleration,0};
            if (p.driving.acceleration.applyClassScaling)
                LimitAISlowYaw(state.input.angularVelocity,state.localVelocity,bodyBasis,context.turningCircleRadius);
        } else {
            auto const force = mode == AIDrivingMode::Recovery ? RecoverAIDrivingForces(brake,p,random) : SlidingAIDrivingForces(brake,p,random);
            state.acceleration = force.bodyAcceleration;
            state.angularAcceleration = {0,force.yawAcceleration,0};
            state.tires.frontSlip = force.frontSlip; state.tires.rearSlip = force.rearSlip;
            motion.velocityRetention = 1;
        }
        IntegrateAIMotion(state,bodyBasis,roadBasis,motion);
        return mode;
    }
}
