#pragma once
#include "NFS4AIControl.h"
#include "NFS4AIForces.h"

namespace OpenNFS::NFS4 {
    enum class AIHandlingDispatch { None, Local, Remote, MirrorVehicle };
    struct AIHandlingPreparation {
        bool suspended{}, disabled{}, raceRunning{}, airborne{}, remote{}, mirrorVehicle{};
        float roadAlignment{1}, clearance{}, friction{1};
        int idleRPM{}, remoteState{};
    };
    // 0x0040ff70 before its selected controller. The original requests 32 Hz,
    // for which its frequency gate always passes; the simulation owns scheduling.
    AIHandlingDispatch PrepareAIHandling(VehicleHandlingState &state, AIHandlingPreparation const &parameters,
        Matrix3 const &bodyBasis, Matrix3 const &roadBasis);
    enum class AIDrivingMode { Normal, Slow, Sliding, Recovery };
    struct AIDrivingContext {
        bool reversing{};
        int raceTick{}, recoveryUntilTick{};
        float turningCircleRadius{};
        float seconds{1.0f/32};
        int elapsedTicks{1};
        bool remoteController{}; // 0x0040fd90, selected by the outer callback.
    };
    // Active-driving portion of 0x0040fb90, after target/gear preparation.
    // The outer dispatcher owns stopped, airborne and overturned vehicles.
    [[nodiscard]] AIDrivingMode SelectAIDrivingMode(AIRecoveryParameters const &parameters,
        AIDrivingContext const &context, RoadRow const &row);
    AIDrivingMode StepAIDriving(VehicleHandlingState &state, AIRecoveryParameters parameters,
        AIDrivingContext const &context, RoadRow const &row, Matrix3 const &bodyBasis,
        Matrix3 const &roadBasis, AILaunchRandom &random);
}
