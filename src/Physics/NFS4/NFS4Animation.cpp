#include "NFS4Animation.h"
#include <stdexcept>

namespace OpenNFS::NFS4 {
    bool SampleAnimation(std::span<AnimationKeyframe const> frames, unsigned delay,
                         int tick, bool oneShot, AnimationPose &pose) {
        if (frames.size() < 2 || frames.size() > 65535 || tick < 0)
            throw std::invalid_argument("NFS4 animation needs at least two frames and a nonnegative tick");
        constexpr unsigned kFallbackDelay = 6;
        constexpr unsigned kMaximumDelay = 400;
        constexpr float kPositionScale = 1.0f / 65536;
        constexpr float kOrientationScale = 1.0f / 16384;
        if (delay == 0 || delay > kMaximumDelay) delay = kFallbackDelay;
        unsigned const interval = static_cast<unsigned>(tick) / delay;
        if (oneShot && interval >= frames.size() - 1) return false;
        auto const &first = frames[interval % (frames.size() - 1)];
        auto const &second = frames[interval % (frames.size() - 1) + 1];
        float const fraction = float(static_cast<unsigned>(tick) % delay) / float(delay);
        float const remaining = 1.0f - fraction;
        std::array<float,4> q;
        std::array<float,3> position;
        for (unsigned axis = 0; axis < 4; ++axis) {
            float const a = float(first.orientation[axis]) * kOrientationScale;
            float const b = float(second.orientation[axis]) * kOrientationScale;
            q[axis] = b * fraction + a * remaining;
        }
        for (unsigned axis = 0; axis < 3; ++axis) {
            float const a = float(first.position[axis]) * kPositionScale;
            float const b = float(second.position[axis]) * kPositionScale;
            position[axis] = b * fraction + a * remaining;
        }
        pose.position = {position[0], position[1], position[2]};
        // 0x005072d0, preserving the original products and subtraction order.
        float const twiceY = q[1] * 2.0f;
        float const twiceZ = q[2] * 2.0f;
        float const twiceWX = (q[3] * q[0]) * 2.0f;
        float const twiceXX = (q[0] * q[0]) * 2.0f;
        float const xy = q[0] * twiceY, xz = q[0] * twiceZ;
        float const yy = q[1] * twiceY, yz = q[1] * twiceZ, zz = q[2] * twiceZ;
        float const wy = q[3] * twiceY, wz = q[3] * twiceZ;
        pose.basis = {(1.0f - yy) - zz, xy + wz, xz - wy,
                      xy - wz, (1.0f - twiceXX) - zz, yz + twiceWX,
                      xz + wy, yz - twiceWX, (1.0f - twiceXX) - yy};
        return true;
    }
}
