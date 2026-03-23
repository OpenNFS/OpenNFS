#include "NFS4Scenery.h"

namespace OpenNFS::NFS4 {
    AnimatedScenery::AnimatedScenery(std::vector<SceneryAnimation> animations)
        : m_animations(std::move(animations)), m_objects(m_animations.size()) {
        Reset();
    }

    void AnimatedScenery::Reset() {
        for (std::size_t index = 0; index < m_animations.size(); ++index) {
            auto const &animation = m_animations[index];
            AnimationPose pose;
            (void)SampleAnimation(animation.frames, animation.delay, 0, false, pose);
            m_objects[index] = {pose.position, animation.half, {}, pose.basis, true, animation.collidable};
        }
    }

    void AnimatedScenery::Advance(int tick) {
        // 0x004391b0, registered in the 64 Hz queue after the 32 Hz pass.
        constexpr float kAnimationTicksPerSecond = 64.0f;
        for (std::size_t index = 0; index < m_animations.size(); ++index) {
            auto const &animation = m_animations[index];
            auto &object = m_objects[index];
            AnimationPose pose;
            (void)SampleAnimation(animation.frames, animation.delay, tick, false, pose);
            object.velocity = {(pose.position.x - object.position.x) * kAnimationTicksPerSecond,
                               (pose.position.y - object.position.y) * kAnimationTicksPerSecond,
                               (pose.position.z - object.position.z) * kAnimationTicksPerSecond};
            object.position = pose.position;
            object.basis = pose.basis;
        }
    }
}
