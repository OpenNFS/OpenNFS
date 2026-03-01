#include "NFS3Dynamics.h"

#include <algorithm>
#include <cmath>

namespace OpenNFS::NFS3 {
    namespace {
        void Scale(Vector3 &v, float scale) { v.x *= scale; v.y *= scale; v.z *= scale; }
        bool IsBurnout(MotionState const &s, MotionEnvironment const &e) {
            return e.throttle >= 0.5f && e.brake >= 0.75f && std::abs(e.steering) > 64 &&
                   std::abs(s.localVelocity.z) <= 5.0f;
        }
    }

    void DampNearStop(MotionState &s, MotionEnvironment const &e) {
        if (e.airborne || e.throttleByte > 31 || e.brakeByte > 31) return;
        float const speed = std::abs(s.localVelocity.z);
        if ((speed > 0.0f && speed < 4.0f && e.gear == 0) || (speed < 5.0f && e.gear >= 2)) {
            Scale(s.velocity, 0.8f);
            Scale(s.angularVelocity, 0.8f);
        }
    }

    void StopBurnoutTranslation(MotionState &s, MotionEnvironment const &e) {
        if (IsBurnout(s, e)) Scale(s.velocity, 0.0f);
    }

    void DampNeutralMotion(MotionState &s, MotionEnvironment const &e) {
        if (e.gear != 1 || std::abs(e.localGravityForward) >= 0.5f) return;
        constexpr float kStraightCoastDamping = 0.9980000257492065f;
        constexpr float kNeutralDamping = 0.9900000095367432f;
        float const factor = std::abs(s.localVelocity.z) >= 20.0f && std::abs(e.steering) <= 32 ?
                             kStraightCoastDamping : kNeutralDamping;
        Scale(s.velocity, factor);
        Scale(s.angularVelocity, factor);
    }

    void DampTurningCircle(MotionState &s, MotionEnvironment const &e) {
        if (IsBurnout(s, e)) s.localAngularVelocity.y = 0.0f;
        else if (std::abs(e.steering) < 4 && e.gear == 0) s.localAngularVelocity.y *= 0.95f;
        float const lateralSpeed = std::abs(s.localVelocity.x);
        float const forwardSpeed = std::abs(s.localVelocity.z);
        bool const sideways = lateralSpeed > forwardSpeed;
        if (lateralSpeed == forwardSpeed) return;
        if (sideways) {
            float const xy = s.localVelocity.x * s.localVelocity.x + s.localVelocity.y * s.localVelocity.y;
            float const speed = std::sqrt(xy + s.localVelocity.z * s.localVelocity.z);
            if (speed >= 2.0f) return;
        }
        constexpr double kOriginalRadiansPerTurn = 6.283184714;
        float const yawRadians = static_cast<float>(std::abs(s.localAngularVelocity.y) * kOriginalRadiansPerTurn);
        float const circumferenceSpeed = (yawRadians * e.turningCircleRadius) * 0.5f;
        if (forwardSpeed < circumferenceSpeed && lateralSpeed < circumferenceSpeed) {
            float ratio = s.localVelocity.z / circumferenceSpeed;
            if (ratio < 0.0f) ratio = -ratio; // Preserve the original negative-zero path.
            s.localAngularVelocity.y *= std::min(ratio, 0.98f);
        } else {
            bool const lowSlip = std::abs(e.slipRatio) < 0.2f;
            s.localAngularVelocity.y *= sideways ? (lowSlip ? 0.9f : 0.95f) : (lowSlip ? 0.95f : 0.99f);
        }
        if (sideways) Scale(s.velocity, forwardSpeed < 5.0f ? 0.7f : 0.8f);
    }

    float YawDemand(float mass, float inverseYawInertia, float worldYawVelocity,
                    float signedPlanarSpeed, int gear, bool airborne) {
        if (airborne) return -0.0f;
        constexpr float kYawSpeedScale = 0.0125f;
        constexpr float kYawSpeedOffset = -0.25f;
        float const speedFactor = std::clamp(std::abs(signedPlanarSpeed) * kYawSpeedScale + kYawSpeedOffset, 0.1f, 1.0f);
        float result = -(mass * inverseYawInertia * std::abs(worldYawVelocity) * 32.0f) * speedFactor;
        if (gear == 0) result *= 0.5f;
        return -result;
    }
}
