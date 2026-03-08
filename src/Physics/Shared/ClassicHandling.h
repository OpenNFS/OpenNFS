#pragma once

#include <cmath>

namespace OpenNFS::Physics {
    // Shared NFS3/High Stakes stages; preserve per-operation binary32 rounding.
    inline float SlipRatio(float lateral, float forward) {
        constexpr float kMinimumSlipSpeed = 5.0f;
        return std::abs(forward) <= kMinimumSlipSpeed ? 0.0f : lateral / forward;
    }
    inline float DampLateralVelocity(float velocity) {
        float const speed = std::abs(velocity);
        float factor = 0.99f;
        if (speed <= 1.0f) factor = 0.9f;
        else if (speed <= 2.0f) {
            factor = (speed - 1.0f) * 0.09f;
            factor += 0.9f;
        }
        return velocity * factor;
    }
    inline float DampHandbrakeVelocity(float velocity, bool handbrake, int gear, bool wetOrSnowy) {
        if (!handbrake) return velocity;
        float const speed = std::abs(velocity);
        if (speed > 1.0f) return velocity * (wetOrSnowy ? 0.9985f : 0.9995f);
        if (speed < 1.0f && gear == 1) return velocity * 0.5f;
        return velocity;
    }
    inline float DampLoadTransfer(float transfer, bool wheelspin, bool wetOrSnowy) {
        if (transfer < 0.0f) {
            transfer *= 0.75f;
            if (wetOrSnowy) transfer *= 1.1f;
        } else if (transfer > 0.0f) {
            if (wheelspin) transfer *= 0.5f;
            if (wetOrSnowy) transfer *= 0.9f;
        }
        return transfer;
    }
}
