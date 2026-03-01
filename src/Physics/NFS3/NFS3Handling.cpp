#include "NFS3Handling.h"
#include "NFS3Float.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    float TorqueAtRPM(TorqueCurve const &curve, int const rpm) {
        float const coordinate = std::clamp(static_cast<float>(rpm) / kTorqueSampleRPM, 0.0f, 40.0f);
        auto const index = static_cast<std::size_t>(coordinate);
        if (coordinate == static_cast<float>(index)) {
            return curve[index];
        }
        float const slope = curve[index + 1] - curve[index];
        // Preserve the original expression rather than replacing it with lerp:
        // rounding changes when the products are reassociated.
        float const intercept = curve[index] - static_cast<float>(index) * slope;
        return slope * coordinate + intercept;
    }

    float SlipRatio(float const lateralVelocity, float const forwardVelocity) {
        constexpr float kSlipMeasurementMinimumSpeed = 5.0f;
        return std::abs(forwardVelocity) <= kSlipMeasurementMinimumSpeed ? 0.0f : lateralVelocity / forwardVelocity;
    }

    float SignedPlanarSpeed(float const lateralVelocity, float const forwardVelocity) {
        float const major = std::max(std::abs(lateralVelocity), std::abs(forwardVelocity));
        float const minor = std::min(std::abs(lateralVelocity), std::abs(forwardVelocity));
        double const minorWeight = minor < major * 0.25f ? 0.088 : minor < major * 0.5f ? 0.186 :
                                   minor < major * 0.75f ? 0.287 : 0.374;
        float const weightedMinor = static_cast<float>(minor * minorWeight);
        float const speed = major + weightedMinor;
        return forwardVelocity < 0.0f ? -speed : speed;
    }

    float SteeringTurns(int const steering, float const forwardVelocity, float const slipRatio,
                         float const minimumSteeringAcceleration, bool const handbrake, bool const airborne) {
        if (airborne) return 0.0f;
        constexpr float kMediumSpeed = 13.4f;
        constexpr float kHighSpeed = 26.7f;
        constexpr float kSpeedAttenuationStart = 40.0f;
        constexpr float kCountersteerSpeedSlope = 0.0056f;
        constexpr float kCountersteerBase = 0.85f;
        constexpr float kCountersteerMinimum = 0.55f;
        float command = static_cast<float>(steering);
        float const speed = std::abs(forwardVelocity);
        if (handbrake && speed > 0.0f) {
            if ((slipRatio < 0.0f && command > 0.0f) || (slipRatio > 0.0f && command < 0.0f)) {
                float const factor = kCountersteerBase - speed * kCountersteerSpeedSlope;
                command *= std::max(factor, kCountersteerMinimum);
            }
        } else {
            bool const intoSlide = (slipRatio > 0.0f && command > 0.0f) || (slipRatio < 0.0f && command < 0.0f);
            float const threshold = forwardVelocity > kHighSpeed ? 0.05f : 0.15f;
            if (forwardVelocity > kMediumSpeed && intoSlide && std::abs(slipRatio) > threshold) {
                float const factor = std::abs(slipRatio) * 2.0f;
                if (factor < 1.0f) command = command * std::abs(slipRatio) * 2.0f;
            }
        }
        if (speed > kSpeedAttenuationStart) {
            float const divisor = std::clamp(static_cast<float>(static_cast<double>(speed) * 0.015), 1.0f, 1.5f);
            command /= divisor;
        }
        constexpr float kSteeringGain = 1.5f;
        constexpr float kDegreesPerTurn = 360.0f;
        command /= kSteeringFullScale;
        return (minimumSteeringAcceleration * kSteeringGain / kDegreesPerTurn) * command;
    }

    float TireGripLoss(float const tireFactor, Weather const weather, bool const specialHandling) {
        float const offsetFactor = tireFactor + -0.8f;
        float denominator;
        float multiplier = 1.0f;
        switch (weather) {
        case Weather::Snow:
            denominator = std::max((specialHandling ? 12.0f : 16.0f) - offsetFactor * 24.0f, 4.0f);
            if (specialHandling) multiplier = 3.0f;
            break;
        case Weather::Rain:
            denominator = std::max((specialHandling ? 16.0f : 24.0f) - offsetFactor * 32.0f, 6.0f);
            if (specialHandling) multiplier = 3.0f;
            break;
        default:
            denominator = std::max(28.0f - offsetFactor * 40.0f, 16.0f);
            break;
        }
        float const reciprocal = 1.0f / denominator;
        return reciprocal * multiplier;
    }

    float DampLateralVelocity(float const velocity) {
        float const speed = std::abs(velocity);
        float factor = 0.99f;
        if (speed <= 1.0f) factor = 0.9f;
        else if (speed <= 2.0f) {
            factor = (speed - 1.0f) * 0.09f;
            factor += 0.9f;
        }
        return velocity * factor;
    }

    float DampHandbrakeVelocity(float const velocity, bool const handbrake, int const gear, Weather const weather) {
        if (!handbrake) return velocity;
        float const speed = std::abs(velocity);
        if (speed > 1.0f) return velocity * (weather == Weather::Dry ? 0.9995f : 0.9985f);
        if (speed < 1.0f && gear == 1) return velocity * 0.5f;
        return velocity;
    }

    int RampSteering(int const current, int const requested, int const turnIn, int const turnOut) {
        bool const returning = (requested >= 0 && current < 0) || (requested <= 0 && current > 0);
        int const target = returning ? 0 : requested;
        int const limit = returning ? turnOut : turnIn;
        return current + std::clamp(target - current, -limit, limit);
    }

    void StepInputs(InputState &state, InputParameters const &parameters,
                    std::uint8_t const throttle, std::uint8_t const brake, int const steering) {
        constexpr int kThrottleRisePerTick = 16;
        int throttleFall = kThrottleRisePerTick;
        if (parameters.steeringTune > 1.0f) {
            // The original stores the tuning adjustment in an unsigned byte.
            throttleFall = static_cast<std::uint8_t>(static_cast<int>(std::nearbyint((parameters.steeringTune - 1.0f) * 60.0f)) +
                                                    kThrottleRisePerTick);
        }
        int const throttleDelta = static_cast<int>(throttle) - state.throttle;
        state.throttle = static_cast<std::uint8_t>(state.throttle + std::clamp(throttleDelta, -throttleFall, kThrottleRisePerTick));
        if (!parameters.digitalBrake) {
            state.brake = brake;
        } else {
            auto const index = state.brake >> 5;
            int const delta = static_cast<int>(brake) - state.brake;
            int const step = static_cast<int>(std::nearbyint(delta < 0 ? parameters.brakeDecrease[index] : parameters.brakeIncrease[index]));
            state.brake = static_cast<std::uint8_t>(state.brake + std::clamp(delta, -step, step));
        }
        state.steering = parameters.digitalSteering
            ? RampSteering(state.steering, steering, static_cast<int>(std::nearbyint(parameters.turnIn)),
                           static_cast<int>(std::nearbyint(parameters.turnOut)))
            : steering;
        state.normalizedThrottle = static_cast<float>(state.throttle) / kPedalFullScale;
        state.normalizedBrake = static_cast<float>(state.brake) / kPedalFullScale;
        // NFS3 deliberately adds one before taking the magnitude.
        state.steeringMagnitude = static_cast<float>(std::abs(state.steering + 1)) / kSteeringFullScale;
    }

    float DampLoadTransfer(float transfer, bool const wheelspin, Weather const weather) {
        if (transfer < 0.0f) {
            transfer *= 0.75f;
            if (weather != Weather::Dry) transfer *= 1.1f;
        } else if (transfer > 0.0f) {
            if (wheelspin) transfer *= 0.5f;
            if (weather != Weather::Dry) transfer *= 0.9f;
        }
        return transfer;
    }

    RoadGrip CalculateRoadGrip(std::array<unsigned, 4> const &surfaces, float const roadNormalY,
                               float const forwardVelocity, float const downforceMultiplier,
                               Weather const weather, bool const assistedGrip, bool const gripCheat) {
        RoadGrip result;
        float const normal = std::clamp(roadNormalY, 0.75f, 1.0f);
        for (std::size_t wheel = 0; wheel < surfaces.size(); ++wheel) {
            if (surfaces[wheel] >= kSurfaceGrip.size()) throw std::invalid_argument("NFS3 surface index exceeds 16-entry table");
            float const road = kSurfaceGrip[surfaces[wheel]];
            float bonus = road * normal * 0.25f;
            if (weather == Weather::Snow) bonus = MultiplyOriginalConstant(bonus, 0.8);
            else if (weather == Weather::Rain) bonus = MultiplyOriginalConstant(bonus, 0.85);
            result.surface[wheel] = (bonus + normal) * road;
            if (assistedGrip || gripCheat) result.surface[wheel] *= 1.41f;
        }
        float const frontMultiplier = assistedGrip ? downforceMultiplier * 1.41f : downforceMultiplier;
        if (std::abs(forwardVelocity) <= 10.0f) result.downforce.fill(frontMultiplier + 1.0f);
        else {
            result.downforce[0] = result.downforce[1] = forwardVelocity * frontMultiplier + 1.0f;
            result.downforce[2] = result.downforce[3] = forwardVelocity * (downforceMultiplier * 1.5f) + 1.0f;
        }
        return result;
    }
}
