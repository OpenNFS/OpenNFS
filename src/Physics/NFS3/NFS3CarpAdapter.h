#pragma once

#include "NFS3VehicleStep.h"
#include <Entities/Car.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    enum class Transmission { Manual, Automatic };

    // Use the preserved original CARP fields, never the legacy Bullet tuning
    // fields or the NFS4 port's resampled torque curve. Inertia belongs to the
    // original rigid-body setup and is supplied explicitly by the caller.
    inline VehicleParameters ParametersFromCarp(LibOpenNFS::Car::PhysicsData const &data,
                                                Transmission transmission, float inverseYawInertia) {
        VehicleParameters result;
        auto copy = [](auto const &source, auto &destination) {
            if (source.size() != destination.size()) throw std::invalid_argument("Incomplete NFS3 CARP array");
            std::copy(source.begin(), source.end(), destination.begin());
        };
        auto &p = result.powertrain;
        copy(data.torqueCurve, p.torque);
        bool const automatic = transmission == Transmission::Automatic;
        result.automatic = automatic;
        copy(automatic ? data.velocityToRpmRatioAutomatic : data.velocityToRpmRatioManual, p.velocityToRPM);
        copy(automatic ? data.gearEfficiencyAutomatic : data.gearEfficiencyManual, p.efficiency);
        copy(data.shiftBlipInRpm, p.shiftBlip);
        copy(data.brakeBlipInRpm, p.brakeBlip);
        p.mass = data.mass;
        p.maximumVelocity = data.maximumVelocityOfCar;
        p.gasOffFactor = data.gasOffFactor;
        p.minimumRPM = static_cast<int>(data.engineMinimumRpm);
        p.redlineRPM = static_cast<int>(data.engineRedlineInRpm);
        p.gearCount = automatic ? data.numberOfGearsAutomatic : data.numberOfGearsManual;
        p.shiftDelay = data.gearShiftDelay;
        p.serialNumber = data.serialNumber;
        copy(data.brakeIncreasingCurve, result.inputs.brakeIncrease);
        copy(data.brakeDecreasingCurve, result.inputs.brakeDecrease);
        result.inputs.turnIn = data.turnInRamp;
        result.inputs.turnOut = data.turnOutRamp;
        result.inverseYawInertia = inverseYawInertia;
        result.frontDriveRatio = data.frontDriveRatio;
        result.maximumBrakingDeceleration = data.maximumBrakingDeceleration;
        result.frontBrakeBias = data.frontBiasBrakeRatio;
        result.frontGripBias = data.frontGripBias;
        result.lateralGripMultiplier = data.lateralAccelerationGripMultiplier;
        result.minimumSteeringAcceleration = data.minimumSteeringAcceleration;
        result.downforceMultiplier = data.aerodynamicDownforceMultiplier;
        result.loadTransferFactor = data.gTransferFactor;
        result.turningCircleRadius = data.turningCircleRadius;
        result.abs = data.usesAntilockBrakeSystem;
        if (!std::isfinite(inverseYawInertia) || inverseYawInertia <= 0 ||
            !std::isfinite(result.lateralGripMultiplier) || result.lateralGripMultiplier <= 0) {
            throw std::invalid_argument("Invalid NFS3 inertia or lateral grip");
        }
        (void)PreparePowertrain(p); // Validate active gearing and drag lookup.
        return result;
    }
}
