#pragma once
#include <array>
#include <cstdint>
#include "NFS4Handling.h"

namespace OpenNFS::NFS4 {
    struct PowertrainCalibration {
        std::array<float,8> speedPerRPM{}, torqueMultiplier{}, inverseRedlineSpeed{};
        float dragCoefficient{};
    };
    // Derived portion of 0x004fcad0, after transmission selection and CARP tuning.
    // gearCount includes reverse and neutral. Inputs must already contain any tuning changes.
    [[nodiscard]] PowertrainCalibration CalibratePowertrain(int gearCount, int redlineRPM, float mass,
        float maximumSpeed, std::array<float,8> const &rpmPerSpeed,
        std::array<float,8> const &efficiency, TorqueCurve const &torque,
        bool tuningEnabled, float aerodynamicTune);
    struct DirectionInputState {
        std::uint8_t throttleRequest{}, brakeRequest{}, requestedGear{}, gear{};
        std::uint8_t throttleInput{}, brakeInput{};
        bool reversePedals{};
        ClassicPhysics::Vector3 localVelocity{};
    };
    struct DirectionInputParameters {
        bool enabled{}, automatic{}, stopped{}, raceRunning{};
        int raceTick{}, raceStartTick{}, rpm{}, idleRPM{};
    };
    // 0x004fe800. Select reverse/neutral/drive and swap pedals when reversing.
    void UpdateDrivingDirection(DirectionInputState &state, DirectionInputParameters const &parameters);
    struct GearState {
        std::uint8_t gear{}, previousGear{};
        bool downshift{};
        std::uint16_t shiftTicks{};
    };
    struct GearParameters {
        int gearCount{}, redlineRPM{};
        std::uint16_t shiftDelay{};
        float maximumSpeed{}, speed{}, throttle{}, slip{};
        std::array<float,8> rpmPerSpeed{}, speedPerRPM{};
    };
    struct DriverInputState {
        DirectionInputState direction{};
        GearState gears{};
        int requestedSteering{}, steering{};
        bool handbrake{}, shifted{}, manualShift{};
        float throttle{}, brake{}, steeringMagnitude{};
        ClassicPhysics::Vector3 velocity{}, angularVelocity{};
    };
    struct DriverInputParameters {
        DirectionInputParameters direction{};
        GearParameters gears{};
        bool tuningEnabled{}, smoothBrakes{}, smoothSteering{}, airborne{}, suppressThrottle{};
        float throttleReleaseTune{1}, steeringRise{}, steeringReturn{};
        std::array<float,8> brakeRise{}, brakeRelease{};
    };
    // Shift events are returned in state for sound/commentary routing by the caller.
    void UpdateDriverInput(DriverInputState &state, DriverInputParameters const &parameters); // 0x004feb60
    // 0x004fe130. True means a shift occurred; the caller routes the shift sound.
    [[nodiscard]] bool ShiftAutomatically(GearState &state, GearParameters const &parameters);
    void LimitManualGear(GearState &state, GearParameters const &parameters); // 0x004fe7a0
    struct PowertrainParameters {
        GearParameters gears{};
        TorqueCurve torque{};
        std::array<float,8> torqueMultiplier{};
        std::array<int,8> shiftRPM{}, brakingShiftRPM{};
        int idleRPM{}, spoilerFunctionType{}, raceMode{};
        bool automatic{}, tuningEnabled{}, airborne{}, stopped{}, damageAllowed{}, suppressOverrunDamage{};
        unsigned requestedGear{}, throttleInput{}, brakeInput{};
        int weather{}, accelerationMode{};
        float forwardVelocity{}, dragCoefficient{}, aerodynamicDamage{}, dragTune{1}, engineBraking{};
    };
    struct PowertrainState {
        GearState gears{};
        int rpm{}, wheelspin{}, engineBrakingState{}, handbrakeTicks{};
        bool handbrake{}, shifted{};
        float engineDamage{};
    };
    [[nodiscard]] float StepPowertrain(PowertrainState &state, PowertrainParameters const &parameters); // 0x004ffa20
}
