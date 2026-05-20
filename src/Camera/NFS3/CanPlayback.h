#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    struct CanKeyframe {
        std::array<std::int32_t, 3> position{}; // Signed 16.16.
        std::array<std::int16_t, 4> quaternion{}; // Signed 2.14, x/y/z/w.
    };

    struct CanPose {
        std::array<float, 3> position{};
        std::array<float, 9> basis{};
    };

    [[nodiscard]] inline unsigned CanFrameTicks(unsigned headerInterval) {
        constexpr unsigned kDefaultInterval = 6;
        constexpr unsigned kMaximumInterval = 400;
        return headerInterval && headerInterval <= kMaximumInterval ? headerInterval : kDefaultInterval;
    }

    // 0x0040f4b0, including 0x004b70f0 and 0x004b7590: sample the raw pose.
    // The caller applies camera attachment and axis conversion.
    // The original blends quaternion components without normalization or sign
    // correction. Preserve that behaviour, including its non-orthogonal matrices.
    [[nodiscard]] inline bool SampleCan(std::span<CanKeyframe const> frames, unsigned headerInterval,
                                        unsigned elapsedTicks, bool loop, CanPose &pose) {
        if (frames.size() < 2) throw std::invalid_argument("CAN playback requires at least two keyframes");
        unsigned const interval = CanFrameTicks(headerInterval);
        auto frame = elapsedTicks / interval;
        auto const segments = frames.size() - 1;
        if (!loop && frame >= segments) return false; // Leave the output untouched.
        frame %= segments;
        float const fraction = static_cast<float>(elapsedTicks % interval) / static_cast<float>(interval);
        float const remaining = 1.f - fraction;
        constexpr float kPositionScale = 1.f / 65536.f;
        constexpr float kQuaternionScale = 1.f / 16384.f;
        auto const &a = frames[frame];
        auto const &b = frames[frame + 1];
        for (unsigned axis = 0; axis < 3; ++axis)
            pose.position[axis] = (static_cast<float>(b.position[axis]) * kPositionScale) * fraction +
                                  (static_cast<float>(a.position[axis]) * kPositionScale) * remaining;
        std::array<float, 4> q;
        for (unsigned axis = 0; axis < 4; ++axis)
            q[axis] = (static_cast<float>(b.quaternion[axis]) * kQuaternionScale) * fraction +
                      (static_cast<float>(a.quaternion[axis]) * kQuaternionScale) * remaining;
        float const twiceY = q[1] * 2.f, twiceZ = q[2] * 2.f;
        float const twiceWX = (q[3] * q[0]) * 2.f;
        float const oneMinusTwiceXX = 1.f - (q[0] * q[0]) * 2.f;
        pose.basis = {
            (1.f - q[1] * twiceY) - q[2] * twiceZ,
            q[0] * twiceY + q[3] * twiceZ,
            q[0] * twiceZ - q[3] * twiceY,
            q[0] * twiceY - q[3] * twiceZ,
            oneMinusTwiceXX - q[2] * twiceZ,
            q[1] * twiceZ + twiceWX,
            q[0] * twiceZ + q[3] * twiceY,
            q[1] * twiceZ - twiceWX,
            oneMinusTwiceXX - q[1] * twiceY};
        return true;
    }
}
