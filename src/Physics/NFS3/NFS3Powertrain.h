#pragma once

#include "NFS3Handling.h"

namespace OpenNFS::NFS3 {
    struct PowertrainParameters {
        TorqueCurve torque{};
        std::array<float, 8> velocityToRPM{};
        std::array<float, 8> efficiency{};
        std::array<int, 8> shiftBlip{};
        std::array<int, 8> brakeBlip{};
        float mass{};
        float maximumVelocity{};
        float gasOffFactor{};
        int minimumRPM{};
        int redlineRPM{};
        int gearCount{}; // Includes reverse (0) and neutral (1).
        int shiftDelay{};
        int serialNumber{};
    };

    struct PowertrainDerived {
        std::array<float, 8> rpmToVelocity{};
        std::array<float, 8> effectiveRatio{};
        float dragCoefficient{};
    };

    struct PowertrainState {
        int rpm{};
        int gear{1};
        int previousGear{1};
        int requestedGear{1};
        int shiftTicks{};
        bool shiftedDown{};
        bool handbrake{};
        bool wheelspin{};
        int handbrakeTicks{};
    };

    struct PowertrainEnvironment {
        float forwardVelocity{};
        float signedPlanarSpeed{};
        float slipRatio{};
        float throttle{};
        std::uint8_t throttleByte{};
        std::uint8_t brakeByte{};
        bool airborne{};
        Weather weather{Weather::Dry};
    };

    // Untuned manual-transmission path in 0x004a78d6. Throws for unsafe data.
    [[nodiscard]] PowertrainDerived PreparePowertrain(PowertrainParameters const &parameters);
    // 0x004a90a0: automatic gear selection using the prepared active gear table.
    // Caller controls when shifting is allowed; the original sound event is
    // intentionally left to the engine. Returns whether a shift occurred.
    [[nodiscard]] bool SelectAutomaticGear(PowertrainParameters const &parameters, PowertrainDerived const &derived,
                                          PowertrainState &state, float signedPlanarSpeed, float slipRatio, float throttle);
    // Manual-transmission path of 0x004aaed1, including the original 0x004a9769
    // low-speed gear correction. Returns longitudinal acceleration before wheel
    // distribution. Automatic shifting and tuning are not implemented here.
    [[nodiscard]] float StepPowertrain(PowertrainParameters const &parameters, PowertrainDerived const &derived,
                                      PowertrainState &state, PowertrainEnvironment const &environment);
}
