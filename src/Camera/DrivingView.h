#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace OpenNFS {
    enum class DrivingView { Cockpit, Near, Far, Orbit };
    constexpr DrivingView NextDrivingView(DrivingView view) {
        return static_cast<DrivingView>((static_cast<unsigned>(view) + 1) % 4);
    }

    // NFS3 camera modes 4 and 3: base height/distance 1/4 and 1.65/5.5.
    // 00423fb0 scales their .25 follow coefficient by .27027027. Preserve
    // the trailing offset independently of car yaw, producing the visible pivot.
    // The exponential extension makes that response independent of render rate.
    class ChaseOffset {
      public:
        glm::vec3 Update(glm::vec3 desired, float seconds, bool reset) {
            constexpr float FollowPerTick = .25f * .27027027f;
            constexpr float CameraTicksPerSecond = 64.f;
            float const blend = 1.f - std::pow(1.f - FollowPerTick, std::max(0.f, seconds) * CameraTicksPerSecond);
            m_offset = reset || !m_ready ? desired : glm::mix(m_offset, desired, blend);
            m_ready = true;
            return m_offset;
        }
      private:
        glm::vec3 m_offset{};
        bool m_ready{};
    };
}
