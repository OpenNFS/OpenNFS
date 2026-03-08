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
        float slipRatio{}, planarSpeed{}, loadTransfer{}, aerodynamicBalance{};
        int motionState{};
    };
    struct VehicleHandlingParameters {
        DriverInputParameters input{};
        PowertrainParameters powertrain{};
        RoadGripParameters grip{};
        TireParameters tires{};
        ClassicPhysics::Matrix3 handlingFrame{ClassicPhysics::kIdentityBasis};
        ClassicPhysics::Vector3 localGravity{};
        std::array<float,4> suspensionDamage{}, wheelDamage{};
        float bodyMass{}, inverseYawInertia{}, wheelbase{};
        float driveFrontFraction{}, brakeStrength{}, brakeFrontFraction{}, gripFrontFraction{};
        float brakingDrag{}, loadTransferScale{};
        bool disableTires{}, enhancedBrakes{};
    };
    // 0x00501860. Inputs must already be in the handling frame, as prepared by
    // 0x00502370. The caller owns race gating, overturned bodies and presentation.
    void StepVehicleHandling(VehicleHandlingState &state, VehicleHandlingParameters const &parameters);
}
