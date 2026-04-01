#pragma once

#include <array>
#include <cstdint>
#include "NFS4Vehicle.h"
#include "NFS4RoadGeometry.h"

namespace OpenNFS::NFS4 {
    struct AIHeading {
        float vehicleTurns{}, targetTurns{}, errorTurns{};
    };
    // Arithmetic portion of 0x0040dfa0. Target selection belongs to race policy.
    [[nodiscard]] AIHeading CalculateAIHeading(int vehicleHeading, ClassicPhysics::Vector3 const &targetDirection);
    // 0x0041b0a0 / 0x0041b110: direction toward a vehicle, optionally leading
    // its position by 0.4 seconds. The caller copies that vehicle's road offset.
    [[nodiscard]] ClassicPhysics::Vector3 AIPursuitDirection(ClassicPhysics::Vector3 const &position,
        ClassicPhysics::Vector3 const &targetPosition, ClassicPhysics::Vector3 const &targetVelocity, bool leadTarget);
    struct AIReverseState {
        bool reversing{}, timed{};
        int endTick{};
    };
    enum class AIReverseCommand { Begin, End, Toggle };
    // 0x0040cf60 and 0x0040d080. Timed reverse ends only after endTick.
    void SetAIReverse(AIReverseState &state, AIReverseCommand command, int durationTicks, int raceTick);
    void UpdateAIReverse(AIReverseState &state, float &appliedLateralOffset, int raceTick);
    // 0x0040e340. A stopped AI holds the brake and damps motion only while
    // grounded and sufficiently aligned with the road; airborne motion survives.
    void HoldStoppedAI(VehicleHandlingState &state, ClassicPhysics::Matrix3 const &bodyBasis,
                       bool airborne, float roadAlignment, float planarSpeed);
    // 0x0040d6b0. Selected AI vehicles constrain low-speed yaw to their turning
    // circle. This modifies world angular velocity, not the cached local value.
    void LimitAISlowYaw(ClassicPhysics::Vector3 &angularVelocity, ClassicPhysics::Vector3 const &localVelocity,
                        ClassicPhysics::Matrix3 const &bodyBasis, float turningCircleRadius);
    // 0x0040dd90. Sample the road's right vector two rows ahead in the AI's
    // travel direction. The result includes vertical velocity on banked roads.
    [[nodiscard]] float AILookaheadLateralSpeed(ClassicPhysics::Vector3 const &velocity,
        RoadScene const &scene, unsigned row, bool oppositeDirection, bool reversedRace);
    // The original AI selects gears from desired speed, independently of the
    // player's throttle-based automatic transmission. Keep its state separate.
    struct AIGearState {
        std::uint8_t gear{2}, requestedGear{2};
        int rpm{}, shiftTicks{};
    };

    struct AIGearParameters {
        int gearCount{}, idleRPM{}, redlineRPM{}, shiftDelay{};
        std::array<float,8> rpmPerSpeed{};
        float desiredSpeed{}, roadSpeed{}, speedLimit{};
        bool reversing{};
        int elapsedTicks{1};
    };

    // 0x0040d2e0. roadSpeed is the absolute road-frame longitudinal velocity.
    // The race/controller supplies the speed limit; physics has no track IDs.
    void UpdateAIGears(AIGearState &state, AIGearParameters const &parameters);

    struct AILateralTarget {
        float requested{}, applied{};
    };
    // 0x0040fe70. Profile lookup belongs to the race, not the motion controller.
    void UpdateAILateralTarget(AILateralTarget &target, float maximumChange,
                               bool followProfile, float profileOffset);

    struct AIMotionParameters {
        ClassicPhysics::Vector3 roadAcceleration{};
        float seconds{1.0f/32.0f};
        int elapsedTicks{1};
        float velocityRetention{}; // Zero disables damping; otherwise applied once per elapsed tick.
        float headingError{}; // Turns, wrapped by the controller to [-.5,.5].
        bool preserveSteering{}; // Original remote-vehicle path.
    };
    // 0x0040e0a0. The controller supplies body-local acceleration and angular
    // acceleration in state; outputs contain world-space accelerations/motion.
    void IntegrateAIMotion(VehicleHandlingState &state, ClassicPhysics::Matrix3 const &bodyBasis,
                           ClassicPhysics::Matrix3 const &roadBasis, AIMotionParameters const &parameters);
}
