#pragma once

#include "NFS3Handling.h"

namespace OpenNFS::NFS3 {
    // 48-byte work record in 0x004ad7a3 (represented with named fields here).
    struct WheelForces {
        float traction{};
        float grip{};
        float downforce{};
        float steeringTurns{};
        float lateralDemand{};
        float verticalDemand{};
        float longitudinalDemand{};
        float lateralForce{};
        float verticalForce{};
        float longitudinalForce{};
        bool front{};
        float skid{};
    };

    struct TireEnvironment {
        float tireFactor{1.0f};
        float lateralGripMultiplier{};
        float minimumSteeringAcceleration{};
        float forwardVelocity{};
        float slipRatio{};
        float throttle{};
        float roadGrip{};
        int gear{1};
        int rpm{};
        int redlineRPM{};
        int steering{};
        int tick{};
        Weather weather{Weather::Dry};
        bool abs{};
        bool specialHandling{};
        bool assistedGrip{};
        bool wheelspin{};
        bool handbrake{};
    };

    struct TireState {
        float frontSkid{};
        float rearSkid{};
        int handbrakeTicks{};
        int slidingWheels{}; // Original counter adds 1 for front, 2 for rear.
    };

    [[nodiscard]] float HandbrakeLateralScale(int ticks);
    void LimitWheelGrip(WheelForces &wheel, TireState const &state, TireEnvironment const &environment);
    void ModelHandbrakeWheel(WheelForces &wheel, TireState &state, TireEnvironment const &environment);
    void ModelWheel(WheelForces &wheel, TireState &state, TireEnvironment const &environment);
}
