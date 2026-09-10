#pragma once
#include <cstdint>

namespace OpenNFS {
    // Host follower policy, not recovered NFS3 AI. Keeping the decision pure
    // lets a replacement controller reuse or replace recovery independently.
    enum class RecoveryAction { Follow, Reverse, Reset };

    inline bool MovedBackwardsOnLoop(std::uint32_t previous, std::uint32_t current, std::uint32_t count) {
        if (!count || previous >= count || current >= count || previous == current) return false;
        auto const forward = (std::uint64_t(current) + count - previous) % count;
        return forward > count / 2;
    }

    inline RecoveryAction ChooseRecovery(bool invalidPose, bool noProgress, unsigned stuckTicks,
                                          unsigned attempts, unsigned stuckThreshold, unsigned maximumAttempts) {
        if (invalidPose || (stuckTicks >= stuckThreshold && attempts >= maximumAttempts)) return RecoveryAction::Reset;
        if (noProgress && stuckTicks >= stuckThreshold) return RecoveryAction::Reverse;
        return RecoveryAction::Follow;
    }
}
