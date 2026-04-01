#pragma once
#include <array>
#include <cstdint>
#include "../Shared/BodyTypes.h"

namespace OpenNFS::NFS4 {
    // 0x0040d650. The AI uses a separate 24-surface dry/rain/snow table.
    [[nodiscard]] float AISurfaceGrip(unsigned surface, unsigned weather, bool blend);

    struct AIBrakingParameters {
        float desiredSpeed{}, speedError{}, roadSpeed{}, localForwardSpeed{}, brakeStrength{};
        bool doubleBraking{}, remote{};
    };
    // 0x0040d550. Returns positive braking magnitude; the caller chooses its sign.
    [[nodiscard]] float AIBrakingForce(std::uint8_t &brakeInput, AIBrakingParameters const &parameters);

    struct AIAccelerationParameters {
        std::array<float,112> accelerationBySpeed{};
        float roadSpeed{}, maximumSpeed{}, overriddenMaximumSpeed{}, speedMultiplier{1};
        float surfaceGrip{1}, aerodynamicDamage{}, engineDamage{};
        std::array<float,2> rearSuspensionDamage{};
        float bodyForwardY{}, driveFrontFraction{}, loadTransferScale{};
        int raceMode{}, difficulty{}, totalRowsTravelled{};
        bool overrideMaximumSpeed{}, scripted{}, boostActive{}, capLaunchAcceleration{};
        bool multiplayer{}, applyClassScaling{};
        int classScaling{}; // Resolved original 0x0040a140 result: 0, 1, or unscaled.
        bool remote{}, remoteCatchup{}, remotePriority{};
        int remoteRowDifference{}, remoteResponseBand{};
    };
    // 0x0040d910. Race policy resolves class scaling and remote observations;
    // this function owns only the original force calculation and brake release.
    [[nodiscard]] float AIAccelerationForce(std::uint8_t &brakeInput, AIAccelerationParameters const &parameters);

    // Defaults initialized by original 0x0040cd20. Kept separate from race policy
    // so a future driver can supply its own targets without changing physics.
    struct AIDrivingTuning {
        float lateralOffsetGain{5}, maximumLateralTargetSpeed{32};
        float maximumLateralAcceleration{38}, lateralVelocityGain{4};
        float headingGain{2.5f}, maximumYawRate{.8f}, maximumYawAcceleration{.8f}, yawVelocityGain{5};
        float lowSpeedThreshold{22.3515f}, lowSpeedLateralScale{.129f}, lowSpeedYawScale{.012f};
    };
    struct AIDrivingParameters {
        AIAccelerationParameters acceleration;
        float headingError{}, lateralOffset{}, targetOffset{}, lookaheadLateralSpeed{};
        float planarSpeed{}, signedRoadSpeed{}, desiredSpeed{}, localForwardSpeed{}, localYawVelocity{};
        float brakeStrength{}, lateralGripMultiplier{}, understeerGradient{};
        std::array<float,2> frontSuspensionDamage{}, frontWheelDamage{};
        bool oppositeDirection{}, reversedRace{}, doubleBraking{};
    };
    struct AIDrivingForces {
        ClassicPhysics::Vector3 roadAcceleration{};
        float yawAcceleration{}, frontSlip{}, rearSlip{};
    };
    // 0x0040e610: normal grounded driving. The caller clears body acceleration
    // and velocity retention, then passes these road/yaw forces to AI integration.
    [[nodiscard]] AIDrivingForces NormalAIDrivingForces(std::uint8_t &brakeInput,
        AIDrivingParameters const &parameters, AIDrivingTuning const &tuning = {});
    struct AISlowDrivingTuning {
        float maximumLateralTargetSpeed{16}, maximumLateralAcceleration{38}, lateralVelocityGain{3};
        float headingGain{2.5f}, maximumYawRate{1.6f}, maximumYawAcceleration{.8f}, yawVelocityGain{10};
        float lateralSpeedScale{.01f}, yawSpeedScale{.02f};
    };
    struct AISlowDrivingForces {
        ClassicPhysics::Vector3 bodyAcceleration{};
        float yawAcceleration{};
    };
    // Force portion of 0x0040eba0. Its optional yaw limiter is applied separately
    // to world angular velocity, before IntegrateAIMotion consumes these forces.
    [[nodiscard]] AISlowDrivingForces SlowAIDrivingForces(std::uint8_t &brakeInput,
        AIDrivingParameters const &parameters, float localLateralSpeed, bool reversing,
        AISlowDrivingTuning const &tuning = {});

    // The AI launch perturbation uses a separate multiplicative generator,
    // not the game's Watcom rand() stream. The race owns this shared state.
    struct AILaunchRandom {
        std::uint32_t state{}, multiplier{};
        [[nodiscard]] unsigned NextVehicle();
    };
    struct AIRecoveryParameters {
        AIDrivingParameters driving;
        float localLateralSpeed{};
        unsigned vehicleIndex{}, gripVariationFlags{};
        std::array<float,2> rearWheelDamage{};
    };
    struct AIRecoveryTuning {
        float maximumLateralTargetSpeed{32}, maximumLateralAcceleration{10}, lateralVelocityGain{5};
        float headingGain{3}, maximumYawRate{3}, maximumYawAcceleration{.2f}, yawVelocityGain{1};
        float lateralSpeedScale{.2f}, yawSpeedScale{.04f};
    };
    struct AIRecoveryForces {
        ClassicPhysics::Vector3 bodyAcceleration{};
        float yawAcceleration{}, frontSlip{}, rearSlip{};
    };
    // 0x0040f570. Body-local correction during the post-collision interval.
    // Road acceleration is zero and velocity retention is one for integration.
    [[nodiscard]] AIRecoveryForces RecoverAIDrivingForces(std::uint8_t &brakeInput,
        AIRecoveryParameters const &parameters, AILaunchRandom &random, AIRecoveryTuning const &tuning = {});
    // 0x0040ee90. Sliding correction adds slip-angle drag and wheel-damage
    // feedback. Like recovery, it supplies body forces and unit retention.
    inline constexpr AIRecoveryTuning kSlidingAITuning{
        .maximumLateralAcceleration=40, .lateralVelocityGain=6,
        .maximumYawAcceleration=1, .yawVelocityGain=10};
    [[nodiscard]] AIRecoveryForces SlidingAIDrivingForces(std::uint8_t &brakeInput,
        AIRecoveryParameters const &parameters, AILaunchRandom &random,
        AIRecoveryTuning const &tuning = kSlidingAITuning);
}
