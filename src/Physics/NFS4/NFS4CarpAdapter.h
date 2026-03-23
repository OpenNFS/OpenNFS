#pragma once

#include "NFS4Simulation.h"
#include <Entities/Car.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    enum class Transmission { Manual, Automatic };

    struct CarpOptions {
        Transmission transmission{Transmission::Manual};
        bool tuningEnabled{true};
        bool directionAssist{}, smoothBrakes{}, smoothSteering{};
    };

    // Stock car setup. Runtime tuning sliders default to one (brake balance to
    // zero); CARP's tuning-factor entries are not themselves slider positions.
    // Field identities come from the original CARP descriptor table, 0x005bd414.
    inline SimulationParameters ParametersFromCarp(LibOpenNFS::Car::PhysicsData const &data,
                                                   CarpOptions const &options = {}) {
        SimulationParameters result;
        auto copy = [](auto const &source, auto &destination) {
            if (source.size() != destination.size()) throw std::invalid_argument("Incomplete NFS4 CARP array");
            std::copy(source.begin(), source.end(), destination.begin());
        };
        if (!std::isfinite(data.lateralAccelerationGripMultiplier) || data.lateralAccelerationGripMultiplier <= 0 ||
            !std::isfinite(data.understeerGradient) || data.understeerGradient <= 0)
            throw std::invalid_argument("Invalid NFS4 lateral grip or understeer gradient");

        bool const automatic = options.transmission == Transmission::Automatic;
        auto &p = result.handling.vehicle;
        auto &gears = p.input.gears;
        gears.gearCount = automatic ? data.numberOfGearsAutomatic : data.numberOfGearsManual;
        gears.redlineRPM = static_cast<int>(data.engineRedlineInRpm);
        gears.shiftDelay = data.gearShiftDelay;
        gears.maximumSpeed = data.maximumVelocityOfCar;
        copy(automatic ? data.velocityToRpmRatioAutomatic : data.velocityToRpmRatioManual, gears.rpmPerSpeed);
        std::array<float,8> efficiency;
        copy(automatic ? data.gearEfficiencyAutomatic : data.gearEfficiencyManual, efficiency);
        copy(data.torqueCurve, p.powertrain.torque);
        auto const calibration = CalibratePowertrain(gears.gearCount, gears.redlineRPM, data.mass,
            gears.maximumSpeed, gears.rpmPerSpeed, efficiency, p.powertrain.torque, options.tuningEnabled, 1);
        gears.speedPerRPM = calibration.speedPerRPM;
        p.powertrain.gears = gears;
        p.powertrain.torqueMultiplier = calibration.torqueMultiplier;
        p.powertrain.dragCoefficient = calibration.dragCoefficient;
        copy(data.shiftBlipInRpm, p.powertrain.shiftRPM);
        copy(data.brakeBlipInRpm, p.powertrain.brakingShiftRPM);
        p.powertrain.idleRPM = static_cast<int>(data.engineMinimumRpm);
        p.powertrain.spoilerFunctionType = data.spoilerFunctionType;
        p.powertrain.automatic = automatic;
        p.powertrain.tuningEnabled = options.tuningEnabled;
        p.powertrain.engineBraking = data.gasOffFactor;
        p.powertrain.damageAllowed = true;

        p.input.direction.automatic = automatic;
        p.input.direction.enabled = options.directionAssist;
        p.input.direction.idleRPM = p.powertrain.idleRPM;
        p.input.tuningEnabled = options.tuningEnabled;
        p.input.smoothBrakes = options.smoothBrakes;
        p.input.smoothSteering = options.smoothSteering;
        copy(data.brakeIncreasingCurve, p.input.brakeRise);
        copy(data.brakeDecreasingCurve, p.input.brakeRelease);
        p.input.steeringRise = data.turnInRamp;
        p.input.steeringReturn = data.turnOutRamp;

        p.tires.tuningEnabled = options.tuningEnabled;
        p.tires.redlineRPM = gears.redlineRPM;
        p.tires.maximumSlip = MaximumTireSlip(1, options.tuningEnabled);
        p.tires.lateralGripMultiplier = data.lateralAccelerationGripMultiplier;
        p.tires.understeerGradient = data.understeerGradient;
        p.tires.minimumSteeringAcceleration = data.minimumSteeringAcceleration;
        p.tires.antiLockBrakes = data.usesAntilockBrakeSystem;
        for (int weather = 0; weather < 3; ++weather)
            result.weatherGripLoss[weather] = TireGripLoss(1, weather, options.tuningEnabled);

        p.bodyMass = data.mass;
        p.turningCircleRadius = data.turningCircleRadius;
        p.driveFrontFraction = data.frontDriveRatio;
        p.brakeStrength = data.maximumBrakingDeceleration;
        p.brakeFrontFraction = std::clamp(data.frontBiasBrakeRatio, .3f, .75f);
        p.gripFrontFraction = data.frontGripBias;
        p.grip.downforce = data.aerodynamicDownforceMultiplier;
        p.grip.adaptiveDownforce = data.spoilerFunctionType == 1;
        p.brakingDrag = data.aerodynamicDownforceMultiplier;
        p.loadTransferScale = data.gTransferFactor;
        result.handling.friction = .98f;

        auto &road = result.road;
        road.playerVehicle = true;
        road.aerodynamics.vehicle = true;
        road.aerodynamics.downforce = data.aerodynamicDownforceMultiplier;
        road.landing.vehicle = road.landing.hasPerformance = road.landing.supportAssist = true;
        road.landing.applySuspensionTuning = options.tuningEnabled;
        road.landing.suspensionStiffness = data.originalSuspensionStiffness;
        return result;
    }
}
