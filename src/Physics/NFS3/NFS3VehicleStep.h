#pragma once

#include "NFS3Dynamics.h"
#include "NFS3Powertrain.h"
#include "NFS3TireModel.h"

namespace OpenNFS::NFS3 {
    struct VehicleParameters {
        PowertrainParameters powertrain{};
        InputParameters inputs{};
        float inverseYawInertia{};
        float frontDriveRatio{};
        float maximumBrakingDeceleration{};
        float frontBrakeBias{};
        float frontGripBias{};
        float lateralGripMultiplier{};
        float minimumSteeringAcceleration{};
        float downforceMultiplier{};
        float loadTransferFactor{};
        float turningCircleRadius{};
        bool abs{};
        bool automatic{};
        bool directionAssist{true};
    };

    struct VehicleState {
        MotionState motion{};
        InputState inputs{};
        PowertrainState powertrain{};
        TireState tires{};
        RoadGrip roadGrip{};
        Vector3 localAcceleration{};
        Vector3 acceleration{};
        Vector3 angularAcceleration{};
        float slipRatio{};
        float signedPlanarSpeed{};
        float loadTransfer{};
        float roadSurfaceGrip{};
        bool reversePedals{};
    };

    struct VehicleEnvironment {
        // Column-major basis, as stored at original car+0x190.
        std::array<float, 9> roadBasis{1, 0, 0, 0, 1, 0, 0, 0, 1};
        std::array<unsigned, 4> wheelSurfaces{};
        float roadNormalY{1};
        unsigned defaultSurface{};
        int tick{512};
        Weather weather{Weather::Dry};
        bool airborne{};
        bool handlingDisabled{};
        bool assistedGrip{};
        bool gripCheat{};
        bool specialHandling{};
    };

    struct DriverInput {
        std::uint8_t throttle{};
        std::uint8_t brake{};
        int steering{};
    };

    // Recovery of 0x004ad7a3's active-race, untuned handling path. Updates
    // velocities, not position/orientation or collision contacts. Those are
    // separate original simulation stages and must not be substituted silently.
    void StepHandling(VehicleParameters const &parameters, PowertrainDerived const &derived,
                            VehicleState &state, VehicleEnvironment const &environment, DriverInput const &input,
                            std::array<WheelForces, 4> *wheelOutput = nullptr);
}
