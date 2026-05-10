#pragma once
#include <LinearMath/btTransform.h>
#include <algorithm>
#include <array>

namespace OpenNFS {
    // Presentation history only; collision and handling always use the latest
    // simulation state. Index zero is the chassis, followed by four wheels.
    class VehicleRenderPose {
      public:
        using Transforms = std::array<btTransform, 5>;
        void Reset(Transforms const &pose) { m_previous = m_current = pose; m_ready = true; }
        void Commit(Transforms const &pose) {
            if (!m_ready) { Reset(pose); return; }
            m_previous = m_current;
            m_current = pose;
        }
        bool Ready() const { return m_ready; }
        Transforms Sample(float fraction) const {
            fraction = std::clamp(fraction, 0.f, 1.f);
            Transforms result;
            for (std::size_t i = 0; i < result.size(); ++i) {
                result[i].setOrigin(m_previous[i].getOrigin().lerp(m_current[i].getOrigin(), fraction));
                result[i].setRotation(m_previous[i].getRotation().slerp(m_current[i].getRotation(), fraction).normalized());
            }
            return result;
        }
      private:
        Transforms m_previous{}, m_current{};
        bool m_ready{};
    };
}
