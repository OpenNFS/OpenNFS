#include "NFS4AIControl.h"
#include "../Shared/OriginalFloat.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <bit>

namespace OpenNFS::NFS4 {
    ClassicPhysics::Vector3 AIPursuitDirection(ClassicPhysics::Vector3 const &position,
        ClassicPhysics::Vector3 const &targetPosition, ClassicPhysics::Vector3 const &targetVelocity, bool leadTarget) {
        constexpr float kLeadSeconds = .4f;
        auto target = targetPosition;
        if (leadTarget) {
            target.x += targetVelocity.x*kLeadSeconds;
            target.y += targetVelocity.y*kLeadSeconds;
            target.z += targetVelocity.z*kLeadSeconds;
        }
        return {target.x-position.x,target.y-position.y,target.z-position.z};
    }

    AIHeading CalculateAIHeading(int vehicleHeading, ClassicPhysics::Vector3 const &targetDirection) {
        constexpr double kPositiveHeadingScale = .00097656;
        constexpr float kNegativeHeadingScale = 1.0f/1024;
        constexpr double kTurnsPerRadian = .159154943092;
        AIHeading result;
        result.vehicleTurns = vehicleHeading > 0 ?
            ClassicPhysics::MultiplyOriginalConstant(float(vehicleHeading),kPositiveHeadingScale) :
            float(vehicleHeading+512)*kNegativeHeadingScale+.5f;
        result.targetTurns = float(std::atan2(double(targetDirection.x),double(targetDirection.z))*kTurnsPerRadian);
        if (result.targetTurns < 0) result.targetTurns += 1;
        result.errorTurns = result.vehicleTurns-result.targetTurns;
        if (result.errorTurns < -.5f) result.errorTurns += 1;
        if (result.errorTurns > .5f) result.errorTurns -= 1;
        return result;
    }

    void SetAIReverse(AIReverseState &state, AIReverseCommand command, int durationTicks, int raceTick) {
        if (command == AIReverseCommand::Begin || (command == AIReverseCommand::Toggle && !state.reversing)) {
            state.reversing = true;
            state.timed = durationTicks != 0;
            if (state.timed) state.endTick = std::bit_cast<std::int32_t>(std::uint32_t(raceTick)+std::uint32_t(durationTicks));
        } else if (command == AIReverseCommand::End) {
            state.reversing = false;
            state.timed = false;
        } else state.reversing = state.timed && raceTick < state.endTick;
    }

    void UpdateAIReverse(AIReverseState &state, float &appliedLateralOffset, int raceTick) {
        if (!state.reversing) return;
        if (state.timed && raceTick > state.endTick) SetAIReverse(state,AIReverseCommand::End,0,raceTick);
        else appliedLateralOffset = 0;
    }

    void LimitAISlowYaw(ClassicPhysics::Vector3 &angular, ClassicPhysics::Vector3 const &velocity,
                        ClassicPhysics::Matrix3 const &basis, float turningCircleRadius) {
        constexpr float kMaximumForwardSpeed = 8.9406f, kRadiansPerTurn = 6.2831855f;
        constexpr float kMaximumYawRetention = .98f, kLateralSlideSpeed = 2;
        if (velocity.z > kMaximumForwardSpeed) return;
        ClassicPhysics::Vector3 local{(angular.x*basis[0]+angular.y*basis[1])+angular.z*basis[2],
            (angular.x*basis[3]+angular.y*basis[4])+angular.z*basis[5],
            (angular.x*basis[6]+angular.y*basis[7])+angular.z*basis[8]};
        float const forward = std::abs(velocity.z), lateral = std::abs(velocity.x);
        float const magnitude = std::sqrt((velocity.x*velocity.x+velocity.y*velocity.y)+velocity.z*velocity.z);
        if (forward > lateral || (forward < lateral && magnitude < kLateralSlideSpeed)) {
            float const speedAtRadius = ((std::abs(local.y)*kRadiansPerTurn)*turningCircleRadius)*.5f;
            if (forward < speedAtRadius && lateral < speedAtRadius)
                local.y *= std::min(std::abs(velocity.z/speedAtRadius),kMaximumYawRetention);
        }
        angular = {(local.x*basis[0]+local.y*basis[3])+local.z*basis[6],
            (local.x*basis[1]+local.y*basis[4])+local.z*basis[7],
            (local.x*basis[2]+local.y*basis[5])+local.z*basis[8]};
    }

    void HoldStoppedAI(VehicleHandlingState &s, ClassicPhysics::Matrix3 const &basis,
                       bool airborne, float roadAlignment, float planarSpeed) {
        using ClassicPhysics::MultiplyOriginalConstant;
        constexpr float kMinimumRoadAlignment = std::bit_cast<float>(0x3f666665u);
        constexpr double kHighSpeedThreshold = 22.3515;
        constexpr double kLowSpeedRetention = .95, kHighSpeedRetention = .98;
        constexpr double kLateralRetention = .85, kYawRetention = .5;
        constexpr float kForwardSlipThreshold = 5, kReverseSlipThreshold = -10;
        constexpr double kRearSlipScale = .1, kLateralSlideRetention = .2;
        constexpr double kYawSlipThreshold = .2;
        if (airborne || roadAlignment <= kMinimumRoadAlignment) return;
        s.tires.frontSlip = s.tires.rearSlip = 0;
        s.powertrain.wheelspin = 0; s.slipRatio = 0;
        s.input.steering = 0; s.input.direction.throttleInput = 0;
        s.input.gears.downshift = false; s.input.handbrake = false;
        s.input.direction.brakeInput = 255; s.tires.slipCounter |= 2;
        auto &velocity = s.localVelocity;
        auto &angular = s.localAngularVelocity;
        velocity.z = MultiplyOriginalConstant(velocity.z,planarSpeed < kHighSpeedThreshold ? kLowSpeedRetention : kHighSpeedRetention);
        velocity.x = MultiplyOriginalConstant(velocity.x,kLateralRetention);
        angular.y = MultiplyOriginalConstant(angular.y,kYawRetention);
        if (velocity.z >= kForwardSlipThreshold || velocity.z <= kReverseSlipThreshold)
            s.tires.rearSlip = MultiplyOriginalConstant(std::abs(velocity.z),kRearSlipScale);
        else velocity.z = MultiplyOriginalConstant(velocity.z,kYawRetention);
        if (std::abs(angular.y) > kYawSlipThreshold) s.tires.rearSlip += std::abs(angular.y);
        if (std::abs(velocity.z) < std::abs(velocity.x)) {
            s.tires.frontSlip = s.tires.rearSlip = std::abs(velocity.x);
            velocity.x = MultiplyOriginalConstant(velocity.x,kLateralSlideRetention);
        }
        auto toWorld = [&](ClassicPhysics::Vector3 const &v) {
            return ClassicPhysics::Vector3{(v.x*basis[0]+v.y*basis[3])+v.z*basis[6],
                (v.x*basis[1]+v.y*basis[4])+v.z*basis[7], (v.x*basis[2]+v.y*basis[5])+v.z*basis[8]};
        };
        s.input.velocity = toWorld(velocity);
        s.input.angularVelocity = toWorld(angular);
    }

    float AILookaheadLateralSpeed(ClassicPhysics::Vector3 const &velocity, RoadScene const &scene,
                                  unsigned row, bool oppositeDirection, bool reversedRace) {
        constexpr int kLookaheadRows = 2;
        if (scene.rows.size()<kLookaheadRows || row>=scene.rows.size())
            throw std::invalid_argument("NFS4 AI lookahead requires a valid row and at least two road rows");
        int const count=int(scene.rows.size());
        int predicted=int(row)+(oppositeDirection!=reversedRace ? -kLookaheadRows : kLookaheadRows);
        if (predicted<0) predicted+=count;
        else if (predicted>=count) predicted-=count;
        auto const &basis=scene.rows[predicted].basis;
        return (velocity.x*basis[0]+velocity.y*basis[1])+velocity.z*basis[2];
    }

    void UpdateAIGears(AIGearState &state, AIGearParameters const &p) {
        if (p.gearCount < 3 || p.gearCount > int(p.rpmPerSpeed.size()))
            throw std::invalid_argument("NFS4 AI requires reverse, neutral and one to six forward gears");

        constexpr float kCruisingSpeedMargin = 10;
        constexpr float kAccelerationSpeedMargin = 20;
        constexpr int kRedlineReserveRPM = 200;
        constexpr double kCruisingShiftRPMFraction = .2;
        constexpr double kAcceleratingShiftRPMFraction = .4;
        constexpr double kCruisingTargetRPMFraction = .5;
        constexpr double kAcceleratingTargetRPMFraction = .8;
        constexpr int kRPMResponseDivisor = 8;
        bool const cruising = std::abs(p.desiredSpeed) <= p.speedLimit + kCruisingSpeedMargin;
        auto fractionOfRedline = [&](double fraction) {
            return ClassicPhysics::MultiplyOriginalConstant(float(p.redlineRPM),fraction);
        };
        float const shiftRPM = fractionOfRedline(cruising ? kCruisingShiftRPMFraction : kAcceleratingShiftRPMFraction);
        float const preferredRPM = cruising ? fractionOfRedline(kCruisingTargetRPMFraction) :
            (std::abs(p.desiredSpeed) <= p.roadSpeed + kAccelerationSpeedMargin ?
             fractionOfRedline(kAcceleratingTargetRPMFraction) : float(p.redlineRPM-kRedlineReserveRPM));

        int targetRPM;
        if (state.shiftTicks > 0) {
            state.shiftTicks -= p.elapsedTicks;
            // Original helper 0x00546c28 truncates toward zero, despite the
            // decompiler describing it as ROUND. This branch has no idle clamp.
            targetRPM = int(shiftRPM);
        } else {
            unsigned selectedGear = state.gear;
            targetRPM = state.rpm;
            if (p.reversing) {
                selectedGear = 0;
                targetRPM = int(-p.rpmPerSpeed[0]*p.roadSpeed);
            } else {
                constexpr float kInitialRPMError = 100000;
                float bestError = kInitialRPMError;
                for (int gear = 2; gear < p.gearCount; ++gear) {
                    float const rpm = p.rpmPerSpeed[gear]*p.roadSpeed;
                    float const error = std::abs(rpm-preferredRPM);
                    if (error < bestError) {
                        bestError = error;
                        selectedGear = unsigned(gear);
                        targetRPM = int(rpm);
                    }
                }
            }
            targetRPM = std::max(targetRPM,p.idleRPM);
            if (state.gear != selectedGear) {
                state.shiftTicks = p.shiftDelay;
                state.gear = state.requestedGear = std::uint8_t(selectedGear);
            }
        }
        if (state.rpm < targetRPM) state.rpm += (targetRPM-state.rpm)/kRPMResponseDivisor;
        else if (state.rpm > targetRPM) state.rpm -= (state.rpm-targetRPM)/kRPMResponseDivisor;
    }

    void UpdateAILateralTarget(AILateralTarget &target, float maximumChange,
                               bool followProfile, float profileOffset) {
        if (followProfile) {
            target.requested = target.applied = profileOffset;
        } else if (target.applied < target.requested) {
            target.applied = std::min(target.applied+maximumChange,target.requested);
        } else if (target.applied > target.requested) {
            target.applied = std::max(target.applied-maximumChange,target.requested);
        }
    }

    void IntegrateAIMotion(VehicleHandlingState &state, ClassicPhysics::Matrix3 const &bodyBasis,
                           ClassicPhysics::Matrix3 const &roadBasis, AIMotionParameters const &p) {
        using ClassicPhysics::Vector3;
        auto toWorld = [](Vector3 const &v, ClassicPhysics::Matrix3 const &basis) {
            return Vector3{(v.x*basis[0]+v.y*basis[3])+v.z*basis[6],
                           (v.x*basis[1]+v.y*basis[4])+v.z*basis[7],
                           (v.x*basis[2]+v.y*basis[5])+v.z*basis[8]};
        };
        state.worldAcceleration = toWorld(state.acceleration,bodyBasis);
        auto &acceleration = state.worldAcceleration;
        auto const correction = toWorld(p.roadAcceleration,roadBasis);
        acceleration.x += correction.x;
        acceleration.y += correction.y;
        acceleration.z += correction.z;
        state.angularAcceleration = toWorld(state.angularAcceleration,bodyBasis);
        auto advance = [&](Vector3 &velocity, Vector3 const &force) {
            velocity.x = force.x*p.seconds+velocity.x;
            velocity.y = force.y*p.seconds+velocity.y;
            velocity.z = force.z*p.seconds+velocity.z;
        };
        advance(state.input.velocity,state.worldAcceleration);
        advance(state.input.angularVelocity,state.angularAcceleration);
        if (std::abs(p.velocityRetention) != 0) {
            for (int tick=0; tick<p.elapsedTicks; ++tick) {
                state.input.velocity.x *= p.velocityRetention;
                state.input.velocity.y *= p.velocityRetention;
                state.input.velocity.z *= p.velocityRetention;
            }
        }
        if (!p.preserveSteering) {
            constexpr float kSteeringPerTurn = -12;
            constexpr float kFixedPointScale = 65536;
            constexpr unsigned kControllerRange = 255;
            constexpr int kMaximumSteering = 127;
            auto const fixed = std::int32_t(std::nearbyint((p.headingError*kSteeringPerTurn)*kFixedPointScale));
            // Original integer multiplication wraps before the arithmetic shift.
            auto const scaled = std::bit_cast<std::int32_t>(std::uint32_t(fixed)*kControllerRange);
            state.input.steering = std::clamp(scaled>>16,-kMaximumSteering,kMaximumSteering);
        }
    }
}
