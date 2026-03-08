#pragma once

#include "NFS3Handling.h"
#include "../Shared/BodyTypes.h"

namespace OpenNFS::NFS3 {
    using ClassicPhysics::Vector3;

    struct MotionState {
        Vector3 velocity{};
        Vector3 angularVelocity{};
        Vector3 localVelocity{};
        Vector3 localAngularVelocity{};
    };

    struct MotionEnvironment {
        float throttle{};
        float brake{};
        float slipRatio{};
        float turningCircleRadius{};
        float localGravityForward{};
        int steering{};
        int gear{1};
        std::uint8_t throttleByte{};
        std::uint8_t brakeByte{};
        bool airborne{};
    };

    // Each function corresponds to one stage in 0x004ad7a3. The distinction
    // between local and world velocities is intentional: these stages do not
    // all refresh the other coordinate frame after mutating a velocity.
    void DampNearStop(MotionState &state, MotionEnvironment const &environment); // 0x004aeffc
    void StopBurnoutTranslation(MotionState &state, MotionEnvironment const &environment); // 0x004ae79b
    void DampNeutralMotion(MotionState &state, MotionEnvironment const &environment); // 0x004af140
    void DampTurningCircle(MotionState &state, MotionEnvironment const &environment); // 0x004aea88
    [[nodiscard]] float YawDemand(float mass, float inverseYawInertia, float worldYawVelocity,
                                  float signedPlanarSpeed, int gear, bool airborne); // 0x004af254
}
