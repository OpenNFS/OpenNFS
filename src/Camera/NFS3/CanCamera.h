#pragma once

#include "CanView.h"
#include "../BaseCamera.h"
#include <Shared/CAN/CanFile.h>
#include <vector>

namespace OpenNFS::NFS3 {
    class CanCamera : public BaseCamera {
      public:
        explicit CanCamera(InputManager const &input) : BaseCamera(CameraMode::CAN_FLYTHROUGH, input) {}

        void Load(std::span<LibOpenNFS::Shared::CameraAnimPoint const> points, unsigned interval) {
            m_frames.clear();
            m_frames.reserve(points.size());
            for (auto const &point : points)
                m_frames.push_back({{point.pt.x, point.pt.y, point.pt.z}, {point.od1, point.od2, point.od3, point.od4}});
            m_interval = interval;
        }
        [[nodiscard]] bool Available() const { return m_frames.size() >= 2; }

        [[nodiscard]] unsigned EndTick() const { return Available() ? static_cast<unsigned>(m_frames.size() - 1) * CanFrameTicks(m_interval) : 0; }
        [[nodiscard]] bool Playing(unsigned tick) const {
            return Available() && tick / CanFrameTicks(m_interval) < m_frames.size() - 1;
        }

        bool Sample(unsigned tick, bool loop, glm::vec3 carPosition, bool holdLast = false) {
            if (!Available()) return false;
            CanPose pose;
            if (!SampleCan(m_frames, m_interval, tick, loop, pose)) {
                if (!holdLast) return false;
                std::array<CanKeyframe, 2> const last{m_frames.back(), m_frames.back()};
                (void)SampleCan(last, 1, 0, false, pose);
            }
            auto const view = MakeCanView(pose, carPosition);
            position = view.position;
            viewMatrix = view.matrix;
            return true;
        }

      private:
        std::vector<CanKeyframe> m_frames;
        unsigned m_interval{6};
    };
}
