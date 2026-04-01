#include "NFS4AIForces.h"
#include "../Shared/OriginalFloat.h"
#include <algorithm>
#include <cmath>

namespace OpenNFS::NFS4 {
    unsigned AILaunchRandom::NextVehicle() {
        constexpr unsigned kVehicleCount = 14;
        std::uint32_t const product = state*multiplier;
        state = product & 0xffff;
        return (((product >> 8) & 0xffff)*kVehicleCount) >> 16;
    }

    namespace {
        constexpr float kLaunchRearSlip = 10;
        AIRecoveryForces RecoveryTargets(std::uint8_t &brakeInput, AIRecoveryParameters const &p,
            AILaunchRandom &random, AIRecoveryTuning const &t, float yawGainScale, bool &launchImpulse) {
            constexpr float kLateralTargetPerYaw = 10, kAcceleratingError = 1;
            constexpr int kLaunchRows = 20;
            constexpr float kLaunchLateralImpulse = .5f, kLaunchYawFraction = .5f;
            auto limit = [](float value, float maximum) { return std::max(std::min(value,maximum),-maximum); };
            auto const &d = p.driving;
            auto const &a = d.acceleration;
            float const headingTarget = limit(-d.headingError*t.headingGain,t.maximumYawRate);
            float const yawTarget = limit(headingTarget,std::abs(d.planarSpeed*t.yawSpeedScale));
            float lateralTarget = limit(headingTarget*kLateralTargetPerYaw,t.maximumLateralTargetSpeed);
            lateralTarget = limit(lateralTarget,d.planarSpeed);
            lateralTarget = limit(lateralTarget,std::abs(d.planarSpeed*t.lateralSpeedScale));
            AIRecoveryForces result;
            result.yawAcceleration = limit(-(d.localYawVelocity-yawTarget)*t.yawVelocityGain*yawGainScale,t.maximumYawAcceleration);
            float lateral = limit(-(p.localLateralSpeed-lateralTarget)*t.lateralVelocityGain,t.maximumLateralAcceleration);
            float const error = std::abs(d.desiredSpeed)-d.localForwardSpeed;
            launchImpulse = false;
            if (error <= kAcceleratingError)
                result.bodyAcceleration.z = -AIBrakingForce(brakeInput,{d.desiredSpeed,error,a.roadSpeed,
                    d.localForwardSpeed,d.brakeStrength,d.doubleBraking,a.remote});
            else {
                result.bodyAcceleration.z = AIAccelerationForce(brakeInput,a);
                if (a.applyClassScaling && a.totalRowsTravelled < kLaunchRows &&
                    result.bodyAcceleration.z == a.accelerationBySpeed[0] && random.NextVehicle() == p.vehicleIndex) {
                    lateral += kLaunchLateralImpulse;
                    result.yawAcceleration = lateral*kLaunchYawFraction+result.yawAcceleration;
                    launchImpulse = true;
                }
            }
            result.bodyAcceleration.x = lateral;
            return result;
        }
        bool VaryRecoveryGrip(AIRecoveryParameters const &p) {
            auto const &a = p.driving.acceleration;
            float const gripThreshold = float((p.gripVariationFlags >> 2) & 7)*.25f;
            bool const varyGrip = a.classScaling == 0 || (a.classScaling == 1 ?
                (p.gripVariationFlags & 0x20) != 0 : (p.gripVariationFlags & 0x60) == 0);
            return a.surfaceGrip < 1 && a.surfaceGrip < gripThreshold && a.applyClassScaling && varyGrip;
        }
    }

    AIRecoveryForces RecoverAIDrivingForces(std::uint8_t &brakeInput, AIRecoveryParameters const &p,
        AILaunchRandom &random, AIRecoveryTuning const &t) {
        using ClassicPhysics::MultiplyOriginalConstant;
        constexpr float kSlipThreshold = 3;
        auto const &d = p.driving;
        auto const &a = d.acceleration;
        bool launchImpulse{};
        auto result = RecoveryTargets(brakeInput,p,random,t,1,launchImpulse);
        float lateral = result.bodyAcceleration.x;
        float const slip = std::abs(p.localLateralSpeed)-kSlipThreshold;
        if (slip > 0) {
            result.frontSlip = result.rearSlip = slip;
            if (VaryRecoveryGrip(p)) {
                if (a.difficulty == 0) {
                    lateral = MultiplyOriginalConstant(lateral,.8);
                    result.yawAcceleration = MultiplyOriginalConstant(result.yawAcceleration,1.5);
                } else if (a.difficulty < 2) {
                    lateral = MultiplyOriginalConstant(lateral,.9);
                    result.yawAcceleration = MultiplyOriginalConstant(result.yawAcceleration,1.25);
                } else if (a.difficulty == 2) {
                    lateral = MultiplyOriginalConstant(lateral,.95);
                    result.yawAcceleration = MultiplyOriginalConstant(result.yawAcceleration,1.1);
                }
            }
        }
        if (launchImpulse) result.rearSlip = kLaunchRearSlip;
        result.bodyAcceleration.x = lateral;
        return result;
    }

    AIRecoveryForces SlidingAIDrivingForces(std::uint8_t &brakeInput, AIRecoveryParameters const &p,
        AILaunchRandom &random, AIRecoveryTuning const &t) {
        using ClassicPhysics::MultiplyOriginalConstant;
        constexpr float kSlipThreshold = 3, kSlipDrag = 4, kForwardSlipScale = .25f;
        constexpr double kTurnsPerRadian = .159154958, kYawFromLateralSpeed = .0125;
        constexpr float kForwardDragSpeedThreshold = 8.9406f;
        auto const &d = p.driving;
        auto const &a = d.acceleration;
        bool launchImpulse{};
        auto result = RecoveryTargets(brakeInput,p,random,t,.5f,launchImpulse);
        float lateral = result.bodyAcceleration.x;
        // FPATAN retains its extended result until multiplication by turns/radian.
        float const slipAngle = float(std::atan2(double(p.localLateralSpeed),double(d.localForwardSpeed))*kTurnsPerRadian);
        auto drag = [&](float speed) {
            float force = -speed*std::abs(slipAngle);
            force *= kSlipDrag;
            force *= a.surfaceGrip;
            force *= d.lateralGripMultiplier;
            return force;
        };
        float const lateralDrag = drag(p.localLateralSpeed);
        if (a.roadSpeed > kForwardDragSpeedThreshold) {
            float forwardDrag = drag(d.localForwardSpeed)*kForwardSlipScale;
            if (a.raceMode == 0 || a.raceMode == 2) {
                float damage = ((d.frontSuspensionDamage[0]+d.frontSuspensionDamage[1])+d.frontWheelDamage[0])+d.frontWheelDamage[1];
                damage *= .25f;
                damage *= kForwardSlipScale;
                forwardDrag = (1+damage)*forwardDrag;
            }
            result.bodyAcceleration.z += forwardDrag;
        }
        lateral += lateralDrag;
        result.yawAcceleration -= MultiplyOriginalConstant(p.localLateralSpeed,kYawFromLateralSpeed);
        float const slip = (std::abs(lateralDrag)+std::abs(p.localLateralSpeed))-kSlipThreshold;
        if (slip > 0) {
            if (slip > 2) result.frontSlip = slip*kForwardSlipScale;
            result.rearSlip = slip*.5f;
            if (VaryRecoveryGrip(p)) {
                float wheelRetention = 1;
                if (a.raceMode == 0 || a.raceMode == 2) {
                    float damage = ((d.frontWheelDamage[0]+d.frontWheelDamage[1])+p.rearWheelDamage[0])+p.rearWheelDamage[1];
                    damage *= .25f;
                    wheelRetention = 1-damage*.5f;
                }
                auto adjust = [&](double lateralScale, double yawScale) {
                    lateral = MultiplyOriginalConstant(wheelRetention,lateralScale)*lateral;
                    result.yawAcceleration = MultiplyOriginalConstant(2-wheelRetention,yawScale)*result.yawAcceleration;
                };
                if (a.difficulty == 0) adjust(.8,1.5);
                else if (a.difficulty < 2) adjust(.9,1.25);
                else if (a.difficulty == 2) adjust(.95,1.1);
            }
        }
        if (launchImpulse) result.rearSlip = kLaunchRearSlip;
        result.bodyAcceleration.x = lateral;
        return result;
    }

    AISlowDrivingForces SlowAIDrivingForces(std::uint8_t &brakeInput, AIDrivingParameters const &p,
        float localLateralSpeed, bool reversing, AISlowDrivingTuning const &t) {
        using ClassicPhysics::MultiplyOriginalConstant;
        constexpr double kRadiansPerTurn = 6.2831853;
        constexpr float kMaximumTargetSpeed = 16.4109f, kAcceleratingError = 1;
        auto limit = [](float value, float maximum) { return std::max(std::min(value,maximum),-maximum); };
        float yawTarget = limit(-p.headingError*t.headingGain,t.maximumYawRate);
        yawTarget = limit(yawTarget,std::abs(p.planarSpeed*t.yawSpeedScale));
        float const angle = p.headingError < 0 ? 1+p.headingError : p.headingError;
        double sine = std::sin(double(MultiplyOriginalConstant(angle,kRadiansPerTurn)));
        if (p.headingError < 0) sine = -sine;
        float lateralTarget = limit(MultiplyOriginalConstant(p.localForwardSpeed,sine),t.maximumLateralTargetSpeed);
        lateralTarget = limit(lateralTarget,std::abs(p.planarSpeed*t.lateralSpeedScale));
        AISlowDrivingForces result;
        result.yawAcceleration = limit(-(p.localYawVelocity-yawTarget)*t.yawVelocityGain,t.maximumYawAcceleration);
        result.bodyAcceleration.x = limit(-(localLateralSpeed-lateralTarget)*t.lateralVelocityGain,t.maximumLateralAcceleration);
        float const target = std::min(std::abs(p.desiredSpeed),kMaximumTargetSpeed);
        float const error = reversing ? 0 : target-p.localForwardSpeed;
        bool const braking = reversing ? p.localForwardSpeed <= -target : error <= kAcceleratingError;
        float const force = braking ? -AIBrakingForce(brakeInput,{p.desiredSpeed,error,p.acceleration.roadSpeed,
            p.localForwardSpeed,p.brakeStrength,p.doubleBraking,p.acceleration.remote}) : AIAccelerationForce(brakeInput,p.acceleration);
        result.bodyAcceleration.z = reversing ? -force : force;
        return result;
    }

    AIDrivingForces NormalAIDrivingForces(std::uint8_t &brakeInput,
        AIDrivingParameters const &p, AIDrivingTuning const &t) {
        using ClassicPhysics::MultiplyOriginalConstant;
        constexpr float kLateralSpeedFraction = .5f, kLateralGainPerSpeed = .0015f;
        constexpr float kRemoteLateralGain = 10, kCorneringSpeedThreshold = 8.9406f;
        constexpr double kRadiansPerTurn = 6.283184714;
        constexpr float kCorneringGripScale = 4, kCorneringUndersteerScale = .8f;
        constexpr float kDamageAverage = .25f, kCorneringDamageScale = .25f;
        constexpr float kSlipSpeedThreshold = 7;
        constexpr double kFrontSlipScale = .15, kRearSlipScale = .5;
        auto limit = [](float value, float maximum) { return std::max(std::min(value,maximum),-maximum); };
        auto const &a = p.acceleration;
        float const direction = p.oppositeDirection == p.reversedRace ? 1.0f : -1.0f;
        bool const remoteCatchup = a.remote && a.remoteCatchup;
        float yawTarget = limit(-p.headingError*t.headingGain,t.maximumYawRate);
        float lateralTarget = limit(-(p.lateralOffset-p.targetOffset)*t.lateralOffsetGain,t.maximumLateralTargetSpeed);
        lateralTarget = limit(lateralTarget,p.planarSpeed*kLateralSpeedFraction);
        if (a.roadSpeed < t.lowSpeedThreshold) {
            lateralTarget = limit(lateralTarget,a.roadSpeed*t.lowSpeedLateralScale);
            yawTarget = limit(yawTarget,a.roadSpeed*t.lowSpeedYawScale);
        }
        AIDrivingForces result;
        result.yawAcceleration = limit(-(p.localYawVelocity-yawTarget)*t.yawVelocityGain,t.maximumYawAcceleration);
        float const gainScale = remoteCatchup ? kRemoteLateralGain : p.localForwardSpeed*kLateralGainPerSpeed+1;
        float lateralLimit = t.maximumLateralAcceleration*gainScale;
        float lateralGain = t.lateralVelocityGain*gainScale;
        if (a.speedMultiplier > 1) { lateralLimit *= a.speedMultiplier; lateralGain *= a.speedMultiplier; }
        float const lateral = limit((-direction*(p.lookaheadLateralSpeed-lateralTarget))*lateralGain,lateralLimit);
        float const error = direction*p.desiredSpeed-direction*p.signedRoadSpeed;
        float force = error <= 0 ? -AIBrakingForce(brakeInput,{p.desiredSpeed,error,a.roadSpeed,
            p.localForwardSpeed,p.brakeStrength,p.doubleBraking,a.remote}) : AIAccelerationForce(brakeInput,a);
        bool const braking = force < 0;
        if (!remoteCatchup && a.roadSpeed > kCorneringSpeedThreshold && force > 0) {
            float const angle = std::abs(p.headingError*.5f);
            // FSIN retains its extended result until the subsequent multiplication.
            double const sine = std::sin(double(MultiplyOriginalConstant(angle,kRadiansPerTurn)));
            float loss = MultiplyOriginalConstant(a.surfaceGrip,sine);
            loss *= -p.lateralGripMultiplier;
            loss *= kCorneringGripScale;
            loss *= kCorneringUndersteerScale;
            loss *= p.understeerGradient;
            if (a.raceMode == 0 || a.raceMode == 2) {
                float damage = ((p.frontSuspensionDamage[0]+p.frontSuspensionDamage[1])+p.frontWheelDamage[0])+p.frontWheelDamage[1];
                damage *= kDamageAverage;
                damage *= kCorneringDamageScale;
                loss = (1+damage)*loss;
            }
            if (loss < 0) force += loss;
        }
        if (!remoteCatchup && p.localForwardSpeed < 0) force = -force;
        float const slip = std::abs(p.lookaheadLateralSpeed)-kSlipSpeedThreshold;
        if (slip > 0) {
            result.frontSlip = MultiplyOriginalConstant(slip,kFrontSlipScale);
            if (braking) result.rearSlip = MultiplyOriginalConstant(slip,kRearSlipScale);
        }
        result.roadAcceleration = {direction*lateral,0,direction*force};
        return result;
    }

    float AISurfaceGrip(unsigned surface, unsigned weather, bool blend) {
        constexpr std::array<std::array<float,3>,24> kGrip{{
            {1,.87f,.75f},{1,.87f,.75f},{.75f,.6525f,.5625f},{.8f,.696f,.6f},
            {.98f,.8526f,.735f},{.8f,.696f,.6f},{.75f,.6525f,.5625f},{.95f,.8265f,.7125f},
            {.75f,.6525f,.5625f},{.75f,.6525f,.5625f},{.98f,.8526f,.735f},{.95f,.8265f,.7125f},
            {.95f,.8265f,.7125f},{.8f,.696f,.6f},{1,.87f,.75f},{.75f,.6525f,.5625f},
            {.98f,.8526f,.735f},{.98f,.8526f,.735f},{.8f,.696f,.6f},{.8f,.696f,.6f},
            {.8f,.696f,.6f},{.8f,.696f,.6f},{.8f,.696f,.6f},{.8f,.696f,.6f}}};
        float const grip = kGrip.at(surface).at(weather);
        return blend ? (grip+1)*.5f : grip;
    }

    float AIBrakingForce(std::uint8_t &brakeInput, AIBrakingParameters const &p) {
        constexpr float kStoppedSpeedTolerance = .5f;
        constexpr float kReleaseBrakeError = -5;
        constexpr float kReverseMultiplier = 2, kRemoteMultiplier = 3;
        if (brakeInput == 255 && p.desiredSpeed == 0 && std::abs(p.speedError) < kStoppedSpeedTolerance)
            return 0;
        brakeInput = 255;
        float force = p.brakeStrength;
        if (p.doubleBraking) force *= kReverseMultiplier;
        if (p.localForwardSpeed < 0) force *= kReverseMultiplier;
        if (p.remote) force *= kRemoteMultiplier;
        else if (p.roadSpeed != 0 && p.speedError > kReleaseBrakeError) brakeInput = 0;
        return force;
    }

    float AIAccelerationForce(std::uint8_t &brakeInput, AIAccelerationParameters const &p) {
        constexpr float kRemoteSpeedMultiplier = 1.05f;
        constexpr float kMaximumSpeedDamageLoss = .46f;
        constexpr double kOverspeedDrag = -.01;
        constexpr float kEasyAcceleration = .9f, kMediumAcceleration = .95f;
        constexpr float kBoostAcceleration = 1.3f;
        constexpr float kPriorityRemoteAcceleration = 1.15f, kDistantRemoteAcceleration = 1.5f;
        constexpr float kNearRemoteAcceleration = 1.2f, kFarRemoteAcceleration = 1.4f;
        constexpr float kLaunchAccelerationLimit = 12;
        constexpr float kEngineDamageLoss = .25f, kAerodynamicDamageLoss = .1f;
        bool const damageEnabled = p.raceMode == 0 || p.raceMode == 2;
        brakeInput = 0;
        float maximumSpeed = p.overrideMaximumSpeed ? p.overriddenMaximumSpeed :
            (p.remote && p.remoteCatchup ? p.maximumSpeed*kRemoteSpeedMultiplier : p.maximumSpeed);
        if (!p.remote && damageEnabled && p.aerodynamicDamage != 0)
            maximumSpeed *= 1-p.aerodynamicDamage*kMaximumSpeedDamageLoss;
        if (p.scripted && (p.remote ? maximumSpeed : maximumSpeed*p.speedMultiplier) < p.roadSpeed) return 0;
        if (maximumSpeed < p.roadSpeed)
            return ClassicPhysics::MultiplyOriginalConstant(p.roadSpeed,kOverspeedDrag);

        int const speedIndex = std::clamp(int(std::nearbyint(p.roadSpeed-.5f)),0,111);
        float force = p.accelerationBySpeed[speedIndex];
        if (p.totalRowsTravelled > 100) {
            if (p.difficulty == 0) force *= kEasyAcceleration;
            else if (p.difficulty < 2) force *= kMediumAcceleration;
            if (p.multiplayer) force *= kRemoteSpeedMultiplier;
        }
        force *= p.surfaceGrip;
        if (p.boostActive) force *= kBoostAcceleration;
        if (p.remote && p.remoteCatchup) {
            if (!p.remotePriority && p.remoteRowDifference > -8 && p.remoteRowDifference < 20) {
                int const band = std::abs(p.remoteResponseBand);
                force *= band < 6 ? kNearRemoteAcceleration : (band < 11 ? kBoostAcceleration : kFarRemoteAcceleration);
            } else force *= p.remotePriority ? kPriorityRemoteAcceleration : kDistantRemoteAcceleration;
        }
        if (p.capLaunchAcceleration && speedIndex < 2) force = std::min(force,kLaunchAccelerationLimit);
        if (p.applyClassScaling && !p.remote) {
            if (p.classScaling == 0) force = ClassicPhysics::MultiplyOriginalConstant(force,.98);
            else if (p.classScaling == 1) force = ClassicPhysics::MultiplyOriginalConstant(force,.99);
        }
        if (damageEnabled && !p.remote) {
            float const suspensionLoss = (p.rearSuspensionDamage[0]+p.rearSuspensionDamage[1])*.5f;
            float const suspensionRetention = 1-suspensionLoss*kEngineDamageLoss;
            float const engineRetention = 1-kEngineDamageLoss*p.engineDamage;
            float const aerodynamicRetention = 1-p.aerodynamicDamage*kAerodynamicDamageLoss;
            // The executable stores after each component; combining retention
            // factors first changes rounding over consecutive simulation steps.
            force *= suspensionRetention;
            force *= engineRetention;
            force *= aerodynamicRetention;
        }
        if (p.scripted) {
            float const grade = -p.bodyForwardY*2;
            float const driveBias = std::clamp(std::abs(grade-(p.driveFrontFraction-.5f)),0.0f,.1f);
            force *= 1-(std::abs(grade)*driveBias)*p.loadTransferScale;
        }
        return force;
    }
}
