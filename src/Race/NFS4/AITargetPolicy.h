#pragma once
#include "AIRoadTargets.h"
#include "../../Physics/NFS4/NFS4AIControl.h"
#include <optional>

namespace OpenNFS::NFS4 {
    struct AITargetState {
        int offRoadTicks{}, recoveryAttempts{};
        float appliedOffset{};
    };
    struct AITargetOptions {
        bool followVehicle{}, leadVehicle{}, centreRoad{}, alternateCentreRoad{}, followProfile{};
        bool remote{}, preventRecovery{};
        int lane{};
        unsigned specifiedRow{};
        float forwardSpeed{}, currentOffset{};
        Vector3 targetPosition{}, targetVelocity{};
        float targetOffset{};
    };
    struct AITargetDecision {
        std::optional<Vector3> direction;
        bool requestRecovery{};
    };
    // 0x0041df60. One lane outside the road is still recoverable by steering.
    inline bool AIOutsideRoadLanes(RoadRow const &row, int lane, bool remote) {
        if (remote) return false;
        if (lane < 0 || lane > 13) return true;
        auto within = [&](int candidate) {
            return candidate >= 0 && candidate <= 13 && candidate >= 6-row.leftLaneCount && candidate <= 7+row.rightLaneCount;
        };
        return !within(lane) && !within(lane-1) && !within(lane+1);
    }
    // 0x0041b8b0: the early recovery branch leaves the target uninitialized.
    // Return an empty direction so the caller handles recovery separately.
    inline AITargetDecision ChooseAITarget(RoadScene const &scene, AIRoadTargetParameters p,
        AITargetState &state, AITargetOptions const &options, AIRoadProfile const &profile) {
        constexpr float kSlowRoadSpeed = 10, kStuckForwardSpeed = 3;
        constexpr int kCentreAttempts = 4, kRecoveryAttempts = 8, kStuckRecoveryTicks = 1000;
        auto const &row = scene.rows.at(p.row);
        p.lateralOffset = state.appliedOffset;
        auto centre = [&] { return Vector3{row.position.x-p.position.x,row.position.y-p.position.y,row.position.z-p.position.z}; };
        if (options.followVehicle || options.leadVehicle) {
            state.appliedOffset = options.targetOffset;
            return {AIPursuitDirection(p.position,options.targetPosition,options.targetVelocity,!options.followVehicle),false};
        }
        if (options.centreRoad || options.alternateCentreRoad) return {centre(),false};
        if (options.followProfile) return {ProfileAIRoadTarget(scene,p,options.currentOffset,profile),false};
        if (options.specifiedRow != 0 && options.specifiedRow != p.row && p.roadSpeed < kSlowRoadSpeed)
            return {OffsetAIRoadTarget(scene,p,options.specifiedRow),false};
        if (!AIOutsideRoadLanes(row,options.lane,options.remote)) {
            state.offRoadTicks = 0;
            if (p.roadSpeed <= kSlowRoadSpeed) {
                if (state.recoveryAttempts > kRecoveryAttempts) {
                    state.recoveryAttempts = 0;
                    return {std::nullopt,true};
                }
                if (state.recoveryAttempts > kCentreAttempts &&
                    (options.lane < 6-row.leftLaneCount || options.lane > 7+row.rightLaneCount)) return {centre(),false};
            } else state.recoveryAttempts = 0;
            return {NormalAIRoadTarget(scene,p),false};
        }
        if (std::abs(options.forwardSpeed) < kStuckForwardSpeed) ++state.offRoadTicks;
        AITargetDecision result{(state.offRoadTicks & 0x20) ? centre() : NormalAIRoadTarget(scene,p),false};
        if (state.offRoadTicks > kStuckRecoveryTicks) {
            state.offRoadTicks = 0;
            result.requestRecovery = !options.preventRecovery;
        }
        return result;
    }
}
