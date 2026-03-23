#pragma once

#include "NFS4RigidBody.h"
#include <span>

namespace OpenNFS::NFS4 {
    struct AnimationKeyframe {
        std::array<std::int32_t,3> position{}; // 16.16 world coordinates.
        std::array<std::int16_t,4> orientation{}; // x,y,z,w at 1/16384 scale.
    };
    struct AnimationPose {
        Vector3 position{};
        Matrix3 basis{kIdentityBasis};
    };
    // 0x0041ec50. The final frame closes the preceding interval; looping uses
    // frameCount-1 intervals. One-shot completion preserves the previous pose.
    // Original interpolation is linear, with no quaternion normalization/slerp.
    [[nodiscard]] bool SampleAnimation(std::span<AnimationKeyframe const> frames, unsigned delay,
                                       int tick, bool oneShot, AnimationPose &pose);
}
