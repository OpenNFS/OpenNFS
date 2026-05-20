#pragma once

#include <array>
#include <cstdint>

// Recovered NFS3 PC handling primitives. Addresses refer to the Modern Patch
// executable identified in doc/physics/NFS3.md. These are independent of Bullet.
namespace OpenNFS::NFS3 {
    inline constexpr float kTickSeconds = 1.0f / 32.0f;
    inline constexpr int kTorqueSampleRPM = 256;
    inline constexpr std::size_t kTorqueSamples = 41;
    inline constexpr int kSteeringFullScale = 128;
    inline constexpr int kPedalFullScale = 255;
    inline constexpr int kHandbrakeTicksLimit = 384;

    enum class Weather { Dry, Rain, Snow };
    using TorqueCurve = std::array<float, kTorqueSamples>;

    // 0x004a8a99: clamps the sample coordinate, including negative/over-range RPM.
    [[nodiscard]] float TorqueAtRPM(TorqueCurve const &curve, int rpm);
    // 0x004ad672: this is a ratio, not atan2, and its cutoff is 5 m/s.
    [[nodiscard]] float SlipRatio(float lateralVelocity, float forwardVelocity);
    // 0x004ad6eb / 0x004967e0: the game uses a piecewise approximation,
    // not Euclidean length, for the signed planar speed used by its gearbox.
    [[nodiscard]] float SignedPlanarSpeed(float lateralVelocity, float forwardVelocity);
    // 0x004ad2e1: result is in turns, not radians.
    [[nodiscard]] float SteeringTurns(int steering, float forwardVelocity, float slipRatio,
                                      float minimumSteeringAcceleration, bool handbrake, bool airborne);
    // 0x004abd9c. The special handling flag is game flag 0x20.
    [[nodiscard]] float TireGripLoss(float tireFactor, Weather weather, bool specialHandling = false);
    // 0x004ae85b / 0x004ae98b: one original simulation tick.
    [[nodiscard]] float DampLateralVelocity(float velocity);
    [[nodiscard]] float DampHandbrakeVelocity(float velocity, bool handbrake, int gear, Weather weather);
    // Scalar portion of 0x004a9bc4, for digital steering.
    [[nodiscard]] int RampSteering(int current, int requested, int turnIn, int turnOut);

    struct InputState {
        std::uint8_t throttle{};
        std::uint8_t brake{};
        int steering{};
        float normalizedThrottle{};
        float normalizedBrake{};
        float steeringMagnitude{};
    };
    struct InputParameters {
        std::array<float, 8> brakeIncrease{};
        std::array<float, 8> brakeDecrease{};
        float turnIn{16.0f};
        float turnOut{32.0f};
        float steeringTune{1.0f};
        bool digitalSteering{true};
        bool digitalBrake{true};
    };
    // Input ramping and pre-start brake override from 0x004a9bc4.
    void StepInputs(InputState &state, InputParameters const &parameters,
                    std::uint8_t throttle, std::uint8_t brake, int steering, bool raceRunning = true);
    // 0x004ae5c2: longitudinal load transfer is asymmetric under braking.
    [[nodiscard]] float DampLoadTransfer(float transfer, bool wheelspin, Weather weather);

    inline constexpr std::array<float, 16> kSurfaceGrip{
        1.0f, 1.0f, 0.75f, 0.8f, 0.98f, 0.8f, 0.65f, 0.95f,
        0.75f, 0.6f, 0.98f, 0.95f, 0.95f, 0.8f, 1.0f, 0.6f};
    struct RoadGrip {
        std::array<float, 4> surface{};
        std::array<float, 4> downforce{};
    };
    // 0x004aab41. Surface indices come from the game's collision query; that
    // query is not reproduced by this scalar function.
    [[nodiscard]] RoadGrip CalculateRoadGrip(std::array<unsigned, 4> const &surfaces,
                                           float roadNormalY, float forwardVelocity, float downforceMultiplier,
                                           Weather weather, bool assistedGrip, bool gripCheat);
}
