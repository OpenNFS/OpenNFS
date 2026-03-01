#include "NFS3TireModel.h"

#include <algorithm>
#include <cmath>

namespace OpenNFS::NFS3 {
    namespace {
        // Rounded pi constants from 0x0053bf1c / 0x0054b6c0. Keep these values
        // to preserve the original tyre calculations.
        constexpr double kOriginalRadiansPerTurn = 6.283184714;
        constexpr double kOriginalTurnsPerRadian = 0.159154958;
        constexpr float kMinorForceWeight = 0.25f;

        float CombinedDemand(float x, float z) {
            x = std::abs(x);
            z = std::abs(z);
            return std::max(x, z) + std::min(x, z) * kMinorForceWeight;
        }

        float SkidLimit(float tireFactor) { return static_cast<float>(static_cast<int>(12.0f - tireFactor * 4.0f)); }

        void Rotate(float &x, float &z, float turns) {
            float const radians = static_cast<float>(turns * kOriginalRadiansPerTurn);
            double const sine = std::sin(static_cast<double>(radians));
            double const cosine = std::cos(static_cast<double>(radians));
            float const cx = static_cast<float>(cosine * x);
            float const sz = static_cast<float>(sine * z);
            float const cz = static_cast<float>(cosine * z);
            float const sx = static_cast<float>(sine * x);
            x = cx - sz;
            z = cz + sx;
        }

        void StoreSkid(WheelForces const &wheel, TireState &state) {
            (wheel.front ? state.frontSkid : state.rearSkid) = wheel.skid;
        }
    }

    float HandbrakeLateralScale(int const ticks) {
        if (ticks <= 0) return 1.0f;
        float const fraction = static_cast<float>(ticks) / kHandbrakeTicksLimit;
        float const centered = fraction - 0.5f;
        float const exponent = static_cast<float>(centered * -12.56636);
        // 0x004f80fa: FLDL2E, multiply, FRNDINT, F2XM1, add one,
        // FSCALE. The intermediate base-two exponent is rounded to binary32.
        constexpr double kLog2E = 1.4426950408889634074;
        float const binaryExponent = static_cast<float>(exponent * kLog2E);
        float const integralExponent = std::nearbyint(binaryExponent);
        float const fractionExponent = binaryExponent - integralExponent;
        float const mantissa = static_cast<float>(std::exp2(static_cast<double>(fractionExponent)));
        float const exponential = std::ldexp(mantissa, static_cast<int>(integralExponent));
        float const denominator = exponential + 1.0f;
        float const loss = static_cast<float>(0.8 / denominator);
        return (1.0f - loss) * 0.75f;
    }

    void LimitWheelGrip(WheelForces &w, TireState const &, TireEnvironment const &e) {
        float const demand = CombinedDemand(w.lateralForce, w.longitudinalForce);
        float const loss = TireGripLoss(e.tireFactor, e.weather, e.specialHandling);
        float const grip = w.grip - loss * w.grip;
        w.skid = 0.0f;
        if (grip < demand) {
            float scale;
            if (e.assistedGrip && !w.front && e.slipRatio > 0.15f) {
                scale = demand == 0.0f ? 1.0f : grip / demand;
                w.skid = e.tick % 4 == 0 ? 0.0f : grip * 2.0f;
                if (e.gear > 2) w.lateralForce *= scale;
                w.longitudinalForce *= scale;
            } else {
                if (std::abs(e.forwardVelocity) > 5.0f || e.wheelspin) w.skid = demand - grip;
                float const excessLoss = (demand - grip) * loss;
                float const gripLoss = grip * loss;
                float extraLoss = std::min(excessLoss, gripLoss);
                if (e.weather == Weather::Rain) extraLoss *= 1.5f;
                else if (e.weather == Weather::Snow) extraLoss *= 2.0f;
                scale = std::abs(demand) <= grip - extraLoss || demand == 0.0f ? 1.0f : (grip - extraLoss) / std::abs(demand);
                float const skidSmoothing = std::max(0.95f - e.tireFactor * 0.25f, 0.5f);
                w.skid = (demand - grip) * skidSmoothing + w.skid * skidSmoothing;
                if (!w.front && e.gear == 2 && e.roadGrip >= 0.95f && e.throttle >= 0.85f && e.rpm >= e.redlineRPM * 0.85f) {
                    w.lateralForce *= scale;
                    w.longitudinalForce = e.assistedGrip ? w.longitudinalForce * scale : scale * 0.5f * w.longitudinalForce;
                }
            }
        }
        if (!w.front && e.wheelspin) {
            w.skid = demand;
            if (e.gear > 1 && e.gear < 4) w.skid *= 4.0f;
        }
        w.skid = std::min(w.skid, SkidLimit(e.tireFactor));
    }

    void ModelHandbrakeWheel(WheelForces &w, TireState &state, TireEnvironment const &e) {
        state.slidingWheels += w.front ? 1 : 2;
        w.skid = w.front ? state.frontSkid : state.rearSkid;
        float grip = w.grip * w.downforce;
        float const demand = CombinedDemand(w.lateralDemand, w.longitudinalDemand);
        if (demand <= grip) w.skid = 0.0f;
        else {
            float const smoothing = std::max(0.95f - e.tireFactor * 0.25f, 0.5f);
            w.skid = (demand - grip) * smoothing + w.skid * smoothing;
        }
        w.skid = std::min(w.skid, SkidLimit(e.tireFactor));
        grip -= grip * TireGripLoss(e.tireFactor, e.weather, e.specialHandling);
        float const scale = std::abs(demand) <= std::abs(grip) ? 0.75f : std::abs(grip / demand);
        w.lateralForce = (w.lateralDemand * scale) * HandbrakeLateralScale(state.handbrakeTicks);
        w.verticalForce = 0.0f;
        w.longitudinalForce = w.traction * scale;
        if (e.gear == 1) {
            w.lateralForce *= 0.05f;
            w.longitudinalForce *= 0.05f;
        }
        StoreSkid(w, state);
    }

    void ModelWheel(WheelForces &w, TireState &state, TireEnvironment const &e) {
        w.skid = 0.0f;
        float const grip = w.grip - TireGripLoss(e.tireFactor, e.weather, e.specialHandling) * w.grip;
        if (w.steeringTurns != 0.0f) Rotate(w.lateralDemand, w.longitudinalDemand, w.steeringTurns);
        bool braking = false;
        if (w.traction < 0.0f && w.longitudinalDemand < 0.0f && (e.throttle <= 0.25f || e.gear != 0)) {
            w.traction = std::max(w.traction, w.longitudinalDemand);
            braking = true;
        } else if (w.traction > 0.0f && w.longitudinalDemand > 0.0f && (e.throttle <= 0.25f || e.gear < 2)) {
            w.traction = std::min(w.traction, w.longitudinalDemand);
            braking = true;
        }
        w.traction *= e.lateralGripMultiplier;
        if (!e.handbrake) state.handbrakeTicks = 0;
        else {
            int const increment = e.weather == Weather::Rain ? 3 : e.weather == Weather::Snow ? 4 : 1;
            state.handbrakeTicks = std::min(state.handbrakeTicks + increment, kHandbrakeTicksLimit);
        }
        if ((e.handbrake && !w.front) || (e.handbrake && w.front && braking && std::abs(w.traction) > w.grip)) {
            ModelHandbrakeWheel(w, state, e);
            return;
        }
        if (braking && std::abs(w.traction) > w.grip && !e.handbrake && e.abs) {
            if (w.traction > w.grip) w.traction = w.grip;
            else if (w.traction < -w.grip) w.traction = -w.grip;
            w.skid = e.tick % 4 == 0 ? 3.0f : 0.0f;
        }
        float const angle = static_cast<float>(std::atan2(static_cast<double>(w.lateralDemand),
                                                        static_cast<double>(std::abs(w.longitudinalDemand))) * kOriginalTurnsPerRadian);
        float const halfAngle = angle * 0.5f;
        float const radians = static_cast<float>(halfAngle * kOriginalRadiansPerTurn);
        float lateral = static_cast<float>(std::sin(static_cast<double>(radians)) * grip);
        lateral = std::abs(lateral * (e.gear == 0 ? 2.0f : 4.0f));
        lateral = std::min(lateral, e.minimumSteeringAcceleration * 2.0f);
        if ((std::abs(e.throttle) < 0.02f && std::abs(e.forwardVelocity) < 13.4f && std::abs(e.steering) > 126) ||
            (std::abs(e.throttle) < 0.015f && std::abs(e.forwardVelocity) < 13.4f)) lateral *= 0.25f;
        lateral = w.lateralDemand >= 0.0f ? std::min(w.lateralDemand, lateral) : std::max(w.lateralDemand, -lateral);
        if (w.front) {
            if (e.handbrake && std::abs(e.forwardVelocity) < 0.5f) lateral = 0.0f;
            w.lateralForce = lateral * 0.8f;
        } else w.lateralForce = lateral * 1.4f;
        w.verticalForce = 0.0f;
        w.longitudinalForce = w.traction;
        LimitWheelGrip(w, state, e);
        if (w.steeringTurns != 0.0f) Rotate(w.lateralForce, w.longitudinalForce, w.steeringTurns);
        StoreSkid(w, state);
    }
}
