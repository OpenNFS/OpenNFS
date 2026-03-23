#pragma once

namespace OpenNFS::NFS4 {
    struct TireForce {
        float longitudinalDemand{}, gripLimit{}, downforce{}, steeringTurns{};
        float lateralVelocity{}, verticalVelocity{}, forwardVelocity{};
        float lateralForce{}, verticalForce{}, longitudinalForce{};
        bool front{};
        float slip{};
    };
    struct TireParameters {
        int weather{}, raceTick{};
        bool assistedGrip{}, tuningEnabled{};
        unsigned gear{};
        int wheelspin{}, rpm{}, redlineRPM{};
        float gripLoss{}, gearingTune{1}, maximumSlip{}, forwardVelocity{}, slipRatio{};
        float surfaceGrip{}, throttle{};
        bool handbrake{}, antiLockBrakes{};
        int steering{};
        float lateralGripMultiplier{}, minimumSteeringAcceleration{}, understeerGradient{1}, planarSpeed{};
    };
    struct TireState {
        float frontSlip{}, rearSlip{};
        int handbrakeTicks{}, slipCounter{}; // Original +0x45c / +0x4ec.
    };
    void CalculateTireForce(TireForce &wheel, TireParameters const &parameters, TireState &state); // 0x00500f20
    void ResolveLockedTire(TireForce &wheel, TireParameters const &parameters, TireState &state); // 0x005008c0
    // 0x00500ad0. Updates the wheel's slip and force components.
    void LimitTireForce(TireForce &wheel, TireParameters const &parameters);
    // 0x00500eb0 / 0x00500e60, including the original x87 exponential stages.
    [[nodiscard]] float HandbrakeGripMultiplier(int handbrakeTicks);
}
