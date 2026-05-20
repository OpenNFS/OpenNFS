#include "NFS3Powertrain.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    namespace {
        constexpr int kReverse = 0;
        constexpr int kNeutral = 1;
        constexpr int kFirst = 2;
        constexpr float kTorqueAccelerationScale = 0.1f;
        constexpr float kDragScale = 0.3675715923309326f;
        constexpr float kDefaultAeroTuneRatio = 2.0f / 3.0f;
        constexpr float kOverSpeedDrag = 0.01f;
        constexpr std::array<int, 8> kWheelspinRPMFall{50, 50, 10, 20, 50, 50, 50, 50};

        float LimitedAcceleration(PowertrainParameters const &parameters, PowertrainDerived const &derived, int gear, int rpm) {
            float const acceleration = TorqueAtRPM(parameters.torque, rpm) * derived.effectiveRatio[gear];
            if (gear == kFirst) return std::min(acceleration, 10.0f);
            if (gear == kReverse) return std::max(acceleration, -6.0f);
            return std::min(acceleration, 8.0f);
        }
    }

    PowertrainDerived PreparePowertrain(PowertrainParameters const &parameters) {
        if (!std::isfinite(parameters.mass) || parameters.mass <= 0.0f ||
            !std::isfinite(parameters.maximumVelocity) || parameters.maximumVelocity <= 0.0f ||
            parameters.gearCount < 3 || parameters.gearCount > 8 || parameters.minimumRPM < 0 ||
            parameters.redlineRPM <= parameters.minimumRPM) {
            throw std::invalid_argument("Invalid NFS3 powertrain parameters");
        }
        for (float torque : parameters.torque) {
            if (!std::isfinite(torque)) throw std::invalid_argument("Non-finite NFS3 torque sample");
        }
        PowertrainDerived result;
        for (int gear = 0; gear < parameters.gearCount; ++gear) {
            float const ratio = parameters.velocityToRPM[gear];
            if (!std::isfinite(ratio) || !std::isfinite(parameters.efficiency[gear])) {
                throw std::invalid_argument("Non-finite NFS3 gear data");
            }
            result.rpmToVelocity[gear] = ratio == 0.0f ? 0.01f : 1.0f / ratio;
            result.effectiveRatio[gear] = (ratio / parameters.mass) * kTorqueAccelerationScale;
            result.effectiveRatio[gear] *= parameters.efficiency[gear];
        }
        int const topGear = parameters.gearCount - 1;
        float const speed = parameters.maximumVelocity;
        float const topRPM = speed * parameters.velocityToRPM[topGear];
        if (!std::isfinite(topRPM) || topRPM < 0.0f || topRPM >= 10496.0f || parameters.efficiency[topGear] == 0.0f) {
            throw std::invalid_argument("NFS3 top-gear drag lookup is outside the torque table");
        }
        int const sample = static_cast<int>(std::nearbyint(topRPM)) / kTorqueSampleRPM;
        if (sample >= static_cast<int>(kTorqueSamples)) throw std::invalid_argument("Invalid NFS3 drag torque index");
        float const topAcceleration = (parameters.torque[sample] * result.effectiveRatio[topGear]) / parameters.efficiency[topGear];
        result.dragCoefficient = topAcceleration / kDefaultAeroTuneRatio;
        result.dragCoefficient /= speed * kDragScale * speed * speed;
        result.dragCoefficient *= 0.98f;
        return result;
    }

    bool SelectAutomaticGear(PowertrainParameters const &p, PowertrainDerived const &d, PowertrainState &s,
                             float signedPlanarSpeed, float slipRatio, float throttle) {
        if (p.gearCount < 3 || p.gearCount > 8 || s.gear < 0 || s.gear >= p.gearCount) {
            throw std::invalid_argument("NFS3 gear outside configured transmission");
        }
        if (s.gear <= kNeutral) return false;
        constexpr float kFullThrottleThreshold = 0.9000000357627869f; // Original float bits 0x3f666667.
        constexpr float kCoastingSlipLimit = 0.10000000149011612f;
        constexpr float kPowerSlipLimit = 0.05000000074505806f;
        int const downshiftRPM = p.redlineRPM - p.redlineRPM / 6;
        int const firstGearDownshiftRPM = p.redlineRPM / 2;
        int const upshiftRPM = p.redlineRPM - p.redlineRPM / 8;
        // Original tests the penultimate ratio, not the top gear's ratio.
        bool const excludeTopGear = p.maximumVelocity < static_cast<float>(p.redlineRPM) * d.rpmToVelocity[p.gearCount - 2];
        int const highestGear = p.gearCount - 1 - static_cast<int>(excludeTopGear);
        int const higher = s.gear < highestGear ? s.gear + 1 : s.gear;
        int const lower = s.gear >= 3 ? s.gear - 1 : s.gear;
        int const twoLower = s.gear >= 4 ? s.gear - 2 : s.gear;
        auto rpmAt = [&](int gear) { return static_cast<int>(std::nearbyint(signedPlanarSpeed * p.velocityToRPM[gear])); };
        int const rpm = rpmAt(s.gear);
        int const lowerRPM = rpmAt(lower);
        int const twoLowerRPM = rpmAt(twoLower);
        float const slip = std::abs(slipRatio);
        auto shift = [&](int gear) {
            if (s.gear == gear) return false;
            s.shiftedDown = gear < s.gear;
            s.previousGear = s.gear;
            s.gear = gear;
            s.shiftTicks = p.shiftDelay;
            return true;
        };
        if (throttle < kFullThrottleThreshold && std::abs(rpm) <= p.redlineRPM) {
            if ((lowerRPM >= firstGearDownshiftRPM || lower != kFirst) &&
                (lowerRPM >= downshiftRPM || lower < 3 || slip >= kCoastingSlipLimit)) return false;
            return shift(lower);
        }
        if (rpm > upshiftRPM && s.gear < highestGear) return shift(higher);
        if (((twoLower == kFirst && twoLowerRPM < firstGearDownshiftRPM) ||
             (twoLower > kFirst && twoLowerRPM < downshiftRPM)) && slip < kPowerSlipLimit && s.gear != twoLower) {
            return shift(twoLower);
        }
        if (((lower == kFirst && lowerRPM < firstGearDownshiftRPM) ||
             (lower > kFirst && lowerRPM < downshiftRPM)) && slip < kPowerSlipLimit) return shift(lower);
        return false;
    }

    void ApplyGearRequest(PowertrainParameters const &p, PowertrainDerived const &d, PowertrainState &s,
                          float forwardVelocity, bool automatic, int raceTick, bool raceRunning) {
        if (s.shiftTicks > 0) --s.shiftTicks;
        if (!raceRunning) return;
        constexpr int kAutomaticLaunchEndTick = 572; // Original race starts at tick 512.
        if (automatic && raceTick < kAutomaticLaunchEndTick) s.requestedGear = kFirst;
        if (s.requestedGear == s.gear) return;
        int selected = s.requestedGear;
        if (automatic && selected >= kFirst) {
            if (selected != kFirst || s.gear >= kFirst) return;
            for (int gear = kFirst; gear < p.gearCount; ++gear)
                if (p.redlineRPM * d.rpmToVelocity[gear] < forwardVelocity) selected = gear;
        }
        s.shiftedDown = !automatic && selected < s.gear && selected > kNeutral;
        s.previousGear = s.gear;
        s.gear = selected;
        s.shiftTicks = p.shiftDelay;
    }

    float StepPowertrain(PowertrainParameters const &p, PowertrainDerived const &d, PowertrainState &s,
                         PowertrainEnvironment const &e, bool automatic) {
        if (s.gear < 0 || s.gear >= p.gearCount || s.requestedGear < 0 || s.requestedGear >= p.gearCount) {
            throw std::invalid_argument("NFS3 gear outside configured transmission");
        }
        bool const overRedline = s.rpm > p.redlineRPM;
        if (overRedline) {
            if (s.rpm > p.redlineRPM + p.redlineRPM / 3) s.handbrake = true;
            s.rpm = p.redlineRPM;
        }
        float drag = d.dragCoefficient * e.forwardVelocity * e.forwardVelocity * e.forwardVelocity *
                     (kDefaultAeroTuneRatio * kDragScale);
        float const speed = std::abs(e.forwardVelocity);
        if (speed > p.maximumVelocity) {
            float const excess = speed - p.maximumVelocity;
            drag += excess * excess * kOverSpeedDrag;
        }
        int targetRPM = std::min(p.redlineRPM, static_cast<int>(std::max(static_cast<float>(p.minimumRPM),
                                                                      p.redlineRPM * e.throttle)));
        float acceleration = 0.0f;
        if (s.gear == kNeutral || s.shiftTicks > 0 || e.airborne) {
            if (e.airborne) targetRPM += p.shiftBlip[kFirst];
            if (s.rpm < targetRPM && s.shiftTicks == 0) {
                s.rpm = std::max(p.minimumRPM, std::min(targetRPM, s.rpm + 250));
            } else if (s.shiftTicks < 1) {
                if (s.rpm >= targetRPM) s.rpm = std::max({targetRPM, s.rpm - 150, p.minimumRPM});
            } else if (!s.shiftedDown) {
                // The executable subtracts a NEGATIVE adjustment: RPM rises on
                // this path. Preserve it even though the name suggests a drop.
                int rise = p.serialNumber == 8 ? 25 : p.shiftDelay < 5 ? 75 : 50;
                if (overRedline) rise *= 2;
                s.rpm = std::max(p.minimumRPM, s.rpm + rise);
            } else {
                if (e.throttle > 0.0f) s.rpm += e.brakeByte < 65 ? p.shiftBlip[s.requestedGear] : p.brakeBlip[s.requestedGear];
                s.rpm = std::max(p.minimumRPM, std::min(p.redlineRPM, s.rpm));
            }
            s.wheelspin = false;
        } else {
            if (automatic) {
                (void)SelectAutomaticGear(p, d, s, e.signedPlanarSpeed, e.slipRatio, e.throttle);
            } else if (e.forwardVelocity < p.redlineRPM * d.rpmToVelocity[kFirst] && s.gear > 4) {
                s.gear = 4;
                s.previousGear = 3;
            }
            int const wheelRPM = std::abs(static_cast<int>(std::nearbyint(e.forwardVelocity * p.velocityToRPM[s.gear])));
            acceleration = LimitedAcceleration(p, d, s.gear, overRedline ? p.redlineRPM : s.rpm);
            int targetDifference = targetRPM - wheelRPM;
            if (std::abs(targetDifference) < 125 && targetRPM < p.redlineRPM - 300) targetDifference = 0;
            int const rpmDifference = s.rpm - wheelRPM;
            s.wheelspin = false;
            bool const movingAgainstGear = (s.gear > kNeutral && e.signedPlanarSpeed < -0.3f && e.throttleByte > 8) ||
                                           (s.gear == kReverse && e.signedPlanarSpeed > 0.3f && e.throttleByte > 8);
            if ((rpmDifference > p.redlineRPM / 6 && s.shiftTicks == 0 && s.gear < 5) || movingAgainstGear) {
                s.wheelspin = true;
                int const fall = targetRPM < 2000 ? 200 : kWheelspinRPMFall[s.gear];
                s.rpm -= std::min(fall, rpmDifference);
            } else if (targetDifference < 0) {
                acceleration = -acceleration * p.gasOffFactor;
                if (s.gear >= kFirst && e.forwardVelocity < 0.0f) acceleration = std::abs(acceleration);
                else if (s.gear == kReverse && e.forwardVelocity > 0.0f) acceleration = -std::abs(acceleration);
                int const adjustment = static_cast<int>(d.rpmToVelocity[s.gear] * 8.0f * 10240.0f);
                s.rpm += std::min(adjustment, -rpmDifference);
                s.rpm = overRedline ? p.redlineRPM : std::max({s.rpm, targetRPM, p.minimumRPM});
                float const gearRedlineSpeed = p.redlineRPM * d.rpmToVelocity[s.gear];
                if (speed > gearRedlineSpeed * 1.15f && s.gear >= kFirst) {
                    s.wheelspin = true;
                    acceleration = (gearRedlineSpeed / speed) * acceleration;
                    s.handbrake = true;
                    int const increment = e.weather == Weather::Rain ? 3 : e.weather == Weather::Snow ? 4 : 1;
                    s.handbrakeTicks = std::min(s.handbrakeTicks + increment, kHandbrakeTicksLimit);
                } else if (!s.handbrake) {
                    s.handbrakeTicks = 0;
                }
            } else if (targetDifference == 0) {
                s.rpm = std::max(p.minimumRPM, wheelRPM);
                acceleration = drag;
            } else {
                if (rpmDifference > 200) s.rpm -= 200;
                else if (rpmDifference < -300) s.rpm += 200;
                else s.rpm = std::max(p.minimumRPM, wheelRPM);
                s.rpm = std::max(p.minimumRPM, std::min(targetRPM, s.rpm));
                float const slipBoost = std::min(std::abs(e.slipRatio) * 0.6f + 1.0f, 1.5f);
                acceleration = acceleration * e.throttle * slipBoost;
            }
            if (s.rpm < p.minimumRPM) {
                s.wheelspin = false;
                acceleration = LimitedAcceleration(p, d, s.gear, p.minimumRPM);
                s.rpm = p.minimumRPM;
            }
        }
        if (e.airborne) return e.forwardVelocity >= 0.0f ? -drag * 0.5f : drag;
        return e.forwardVelocity >= 0.0f ? acceleration - drag : drag * 2.0f + acceleration;
    }
}
