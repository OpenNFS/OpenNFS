#pragma once

#include "NFS4Powertrain.h"
#include "NFS4TireForces.h"

namespace OpenNFS::NFS4 {
    // Persistent outputs of the handling callback. World pose remains owned by
    // the body/road simulation; this update changes motion and driver state.
    struct VehicleHandlingState {
        DriverInputState input{};
        PowertrainState powertrain{};
        TireState tires{};
        ClassicPhysics::Vector3 localVelocity{}, localAngularVelocity{};
        ClassicPhysics::Vector3 acceleration{}, worldAcceleration{}, angularAcceleration{};
        RoadGrip grip{};
        float slipRatio{}, planarSpeed{}, loadTransfer{}, aerodynamicBalance{}, surfaceGrip{};
        int motionState{};
    };
    // 0x004ff580. Recovery selects first gear and clears handling motion/slip.
    // RPM, shift history, damage and driver requests survive this reset.
    void ResetVehicleHandling(VehicleHandlingState &state);

    struct VehicleHandlingParameters {
        DriverInputParameters input{};
        PowertrainParameters powertrain{};
        RoadGripParameters grip{};
        TireParameters tires{};
        ClassicPhysics::Matrix3 handlingFrame{ClassicPhysics::kIdentityBasis};
        ClassicPhysics::Vector3 localGravity{};
        std::array<float,4> suspensionDamage{}, wheelDamage{};
        float bodyMass{}, inverseYawInertia{}, turningCircleRadius{};
        float driveFrontFraction{}, brakeStrength{}, brakeFrontFraction{}, gripFrontFraction{};
        float brakingDrag{}, loadTransferScale{};
        bool disableTires{}, enhancedBrakes{};
    };
    // 0x00501860. Inputs must already be in the handling frame, as prepared by
    // 0x00502370. The caller owns race gating, overturned bodies and presentation.
    void StepVehicleHandling(VehicleHandlingState &state, VehicleHandlingParameters const &parameters);
    // 0x0044dc60, after collisions: a clean takeoff damps pitch and applies the
    // player's acceleration-dependent pitch/roll impulse in the body frame.
    void ApplyTakeoffRotation(ClassicPhysics::Vector3 &angularVelocity,
        ClassicPhysics::Vector3 &localAngularVelocity, ClassicPhysics::Matrix3 const &bodyBasis,
        ClassicPhysics::Vector3 const &velocity, ClassicPhysics::Vector3 const &roadNormal,
        ClassicPhysics::Vector3 const &acceleration, bool leftRoad, float impact, bool playerVehicle);
    // 0x004f39c0. Sliding friction for bodies outside the ordinary handling path.
    void DampOverturnedMotion(ClassicPhysics::Vector3 &velocity, ClassicPhysics::Vector3 &angularVelocity,
        ClassicPhysics::Matrix3 const &roadFrame, float clearance, float friction, bool airborne, bool disabled);
    struct PlayerHandlingParameters {
        VehicleHandlingParameters vehicle{};
        ClassicPhysics::Matrix3 roadFrame{ClassicPhysics::kIdentityBasis};
        float roadAlignment{1}, clearance{}, friction{1};
        bool disabled{};
    };
    // Player-physics portion of 0x00502370. AI dispatch and performance statistics
    // belong to the caller; statistics are recorded after either physics branch.
    void StepPlayerHandling(VehicleHandlingState &state, PlayerHandlingParameters const &parameters);
}
