#pragma once
#include "../../Physics/VehiclePhysics.h"
#include <Entities/TrackVRoad.h>
#include <glm/gtx/vector_angle.hpp>
#include <span>
#include <array>
#include <algorithm>

namespace OpenNFS {
    enum class RacerState { TRACK_FOLLOWING, STUCK_REVERSING, RESETTING };
    struct DriverObservation {
        RacerState state{};
        float speedKmh{}, maximumSpeedKmh{};
        unsigned roadRow{}, reverseAttempts{};
        glm::vec3 position{}, forward{};
        std::span<LibOpenNFS::TrackVRoad const> road;
        std::array<float, 19> clearance{};
        bool explicitReverseGear{};
        Gear currentGear{Gear::NEUTRAL};
    };
    struct DriverDecision {
        VehicleControls controls;
        unsigned targetRow{};
        glm::vec3 targetPosition{};
        bool apply{};
    };
    class DriverPolicy {
      public:
        virtual ~DriverPolicy() = default;
        virtual DriverDecision Decide(DriverObservation const &observation) = 0;
    };
    // The existing track follower, isolated from cars, graphics, input and race
    // rules. New drivers can consume the same observation and return controls.
    class TrackFollowingDriver final : public DriverPolicy {
      public:
        DriverDecision Decide(DriverObservation const &view) override {
            DriverDecision result;
            auto &controls = result.controls;
            if (view.state == RacerState::RESETTING || view.road.empty()) return result;
            result.apply = true;
            constexpr unsigned LeftRay = 0, FrontLeftRay = 8, FrontRay = 9, FrontRightRay = 10, RightRay = 18;
            if (view.state == RacerState::STUCK_REVERSING) {
                float const left = view.clearance[LeftRay] + view.clearance[FrontLeftRay] * 3.f;
                float const right = view.clearance[RightRay] + view.clearance[FrontRightRay] * 3.f;
                float steer = std::clamp((right - left) / 20.f, -1.f, 1.f) * .5f;
                if (std::abs(steer) < .1f) steer = view.reverseAttempts % 2 ? .3f : -.3f;
                controls.steeringAngle = steer;
                controls.accelerate = view.explicitReverseGear;
                controls.reverse = !view.explicitReverseGear;
                if (view.explicitReverseGear) controls.gear = Gear::REVERSE;
                return result;
            }
            unsigned const speedRatio = static_cast<unsigned>((view.speedKmh / view.maximumSpeedKmh) * 10);
            result.targetRow = view.roadRow + 2 + speedRatio * 4;
            result.targetPosition = view.road[result.targetRow % view.road.size()].position;
            float const angle = glm::orientedAngle(glm::normalize(view.forward),
                glm::normalize(result.targetPosition - view.position), glm::vec3(0, 1, 0));
            float const steer = std::max(.6f - view.speedKmh / view.maximumSpeedKmh, .1f) * angle;
            controls.accelerate = std::abs(steer - angle) < .15f || view.speedKmh <= 20.f;
            controls.left = view.clearance[FrontRightRay] < 1.f;
            controls.right = view.clearance[FrontLeftRay] < 1.f;
            if (!controls.left && !controls.right) controls.steeringAngle = steer;
            controls.brake = view.clearance[FrontRay] <= 1.f;
            if (view.explicitReverseGear && view.currentGear == Gear::REVERSE) controls.gear = Gear::GEAR_1;
            return result;
        }
    };
}
