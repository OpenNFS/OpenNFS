#pragma once

#include "NFS4Animation.h"
#include "NFS4BodyCollision.h"

namespace OpenNFS::NFS4 {
    struct SceneryAnimation {
        std::vector<AnimationKeyframe> frames;
        unsigned delay{};
        Vector3 half{};
        bool collidable{};
    };

    // Owns the animation clock's collision poses. Renderers consume these same
    // poses; they must not advance animations independently of simulation time.
    class AnimatedScenery {
      public:
        explicit AnimatedScenery(std::vector<SceneryAnimation> animations = {});
        void Reset();
        void Advance(int tick);
        [[nodiscard]] std::span<TrackCollisionObject const> Objects() const { return m_objects; }

      private:
        std::vector<SceneryAnimation> m_animations;
        std::vector<TrackCollisionObject> m_objects;
    };
}
