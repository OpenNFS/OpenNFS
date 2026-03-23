#pragma once

#include <array>
#include "../Shared/BodyTypes.h"

namespace OpenNFS::NFS4 {
    // 0x00500750 / 0x00500860. Restricted race modes force tire tuning to one.
    [[nodiscard]] float TireGripLoss(float tireTune, int weather, bool tuningEnabled);
    [[nodiscard]] float MaximumTireSlip(float tireTune, bool tuningEnabled);
    struct MotionCorrectionParameters {
        unsigned gear{}, throttleInput{}, brakeInput{};
        int steering{};
        bool airborne{};
        float throttle{}, brake{}, forwardVelocity{}, slip{}, turningCircleRadius{}, forwardGravity{};
    };
    void StopAtFullLock(ClassicPhysics::Vector3 &velocity, MotionCorrectionParameters const &parameters); // 0x005027c0
    void DampCoasting(ClassicPhysics::Vector3 &velocity, ClassicPhysics::Vector3 &angularVelocity,
                      MotionCorrectionParameters const &parameters); // 0x00502ca0
    void DampNeutral(ClassicPhysics::Vector3 &velocity, ClassicPhysics::Vector3 &angularVelocity,
                     MotionCorrectionParameters const &parameters); // 0x00502db0
    void DampYaw(ClassicPhysics::Vector3 &velocity, float &localYaw,
                 ClassicPhysics::Vector3 const &localVelocity, MotionCorrectionParameters const &parameters); // 0x005029b0
    using TorqueCurve = std::array<float, 21>;
    // 0x004fdac0. Race modes 0 and 2 apply engine damage; others bypass it.
    [[nodiscard]] float TorqueAtRPM(TorqueCurve const &curve, int rpm, float engineDamage, int raceMode);
    [[nodiscard]] float SlipRatio(float lateral, float forward);
    [[nodiscard]] float SignedPlanarSpeed(float lateral, float forward);
    [[nodiscard]] float DampLateralVelocity(float velocity);
    [[nodiscard]] float DampHandbrakeVelocity(float velocity, bool handbrake, int gear, int weather);
    [[nodiscard]] float DampLoadTransfer(float transfer, bool wheelspin, int weather);
    // 0x005014e0. Damage order: front left/right, rear left/right.
    [[nodiscard]] float SteeringTurns(int steering, float forwardVelocity, float slip,
        float minimumSteeringAcceleration, bool handbrake, bool airborne,
        std::array<float,4> const &wheelDamage);
    // 0x00502e70. Positive resistance magnitude, except original airborne -0.
    [[nodiscard]] float YawResistance(float angularVelocity, float speed, float mass,
                                      float inverseYawInertia, unsigned gear, bool airborne);
    struct RoadGripParameters {
        std::array<int,4> wheelSurfaces{-1,-1,-1,-1}; // -1 means no polygon contact.
        unsigned bodySurface{};
        bool airborne{}, blendSurfaceGrip{}, assistedGrip{}, gripCheat{}, adaptiveDownforce{};
        int weather{}; // 1 rain, 2 snow.
        float roadNormalY{1}, forwardVelocity{}, downforce{}, aerodynamicDamage{}, brake{};
        float aerodynamicBalance{}; // Original +0x970, retained unless adaptive braking overrides it.
    };
    struct RoadGrip {
        std::array<float,4> surface{}, downforce{};
        float aerodynamicBalance{};
    };
    [[nodiscard]] float SurfaceGrip(unsigned surface);
    [[nodiscard]] RoadGrip CalculateRoadGrip(RoadGripParameters const &parameters); // 0x004ff6b0
    // 0x005026d0. The caller also clears its vertical acceleration component.
    [[nodiscard]] float LongitudinalAcceleration(float force, float lateralGripMultiplier, float gearingTune,
                                                unsigned gear, int weather, bool tuningEnabled);
}
