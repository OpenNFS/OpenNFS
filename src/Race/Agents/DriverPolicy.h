#pragma once
#include "../../Physics/VehiclePhysics.h"
#include <Entities/TrackVRoad.h>
#include <algorithm>
#include <array>
#include <glm/gtx/vector_angle.hpp>
#include <span>

namespace OpenNFS {
    enum class RacerState {
        TRACK_FOLLOWING,
        STUCK_REVERSING,
        RESETTING
    };
    struct DriverObservation {
        RacerState state{};
        float speedKmh{}, maximumSpeedKmh{};
        float wheelbase{2.6f}, maximumSteer{.6f};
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
    // Distance-based pursuit and curvature speed planning. No game-specific
    // asset data or physics implementation is needed by this driver.
    class TrackFollowingDriver final : public DriverPolicy {
      public:
        DriverDecision Decide(DriverObservation const &view) override {
            DriverDecision result;
            auto &controls = result.controls;
            if (view.state == RacerState::RESETTING || view.road.empty())
                return result;
            result.apply = true;
            constexpr unsigned LeftRay = 0, FrontLeftRay = 8, FrontRay = 9, FrontRightRay = 10, RightRay = 18;
            if (view.state == RacerState::STUCK_REVERSING) {
                float const left = view.clearance[LeftRay] + view.clearance[FrontLeftRay] * 3.f;
                float const right = view.clearance[RightRay] + view.clearance[FrontRightRay] * 3.f;
                float steer = std::clamp((right - left) / 20.f, -1.f, 1.f) * .5f;
                if (std::abs(steer) < .1f)
                    steer = view.reverseAttempts % 2 ? .3f : -.3f;
                controls.steeringAngle = steer;
                controls.accelerate = view.explicitReverseGear;
                controls.reverse = !view.explicitReverseGear;
                if (view.explicitReverseGear)
                    controls.gear = Gear::REVERSE;
                return result;
            }
            constexpr float LateralAcceleration = 2.5f, BrakingAcceleration = 4.f;
            constexpr float CruiseSpeed = 20.f;
            constexpr float MinimumLookahead = 5.f, MaximumLookahead = 24.f, LookaheadSeconds = .65f;
            constexpr float BendSampleSpacing = 8.f, PlanningDistance = 88.f;
            constexpr float FrontBumperClearance = 2.5f, RangefinderNoHit = 5.f;
            float const speed = std::max(0.f, view.speedKmh / 3.6f);
            auto flat = [](glm::vec3 v) { return glm::vec3(v.x, 0, v.z); };
            auto const forward = flat(view.forward);
            if (glm::dot(forward, forward) < .001f) {
                controls.brake = true;
                return result;
            }
            unsigned const count = static_cast<unsigned>(view.road.size());
            unsigned const row = view.roadRow % count;
            // The asset loader supplies a safe driving path independently of
            // the reference line used for road indexing and collision data.
            auto roadPoint = [&](unsigned index) { return view.road[index].position + view.road[index].drivingLineOffset; };
            auto const segment = roadPoint((row + 1) % count) - roadPoint(row);
            float const lengthSquared = glm::dot(segment, segment);
            float const fraction =
                lengthSquared > .001f ? std::clamp(glm::dot(view.position - roadPoint(row), segment) / lengthSquared, 0.f, 1.f) : 0.f;
            auto const origin = roadPoint(row) + fraction * segment;
            auto sample = [&](float distance, unsigned *target = nullptr) {
                auto start = origin;
                for (unsigned step = 0; step < count; ++step) {
                    unsigned const next = (row + step + 1) % count;
                    auto const end = roadPoint(next);
                    float const length = glm::length(end - start);
                    if (length > .001f && distance <= length) {
                        if (target)
                            *target = next;
                        return glm::mix(start, end, distance / length);
                    }
                    distance -= length;
                    start = end;
                }
                if (target)
                    *target = row;
                return origin;
            };
            float const lookahead = std::clamp(MinimumLookahead + speed * LookaheadSeconds, MinimumLookahead, MaximumLookahead);
            result.targetPosition = sample(lookahead, &result.targetRow);
            auto const delta = flat(result.targetPosition - view.position);
            auto const facing = glm::normalize(forward);
            float const lateral = facing.z * delta.x - facing.x * delta.z;
            float const steer = std::atan2(2.f * view.wheelbase * lateral, std::max(glm::dot(delta, delta), 1.f));
            controls.steeringAngle = std::clamp(steer, -view.maximumSteer, view.maximumSteer);
            float desiredSpeed = std::min(view.maximumSpeedKmh > 0 ? view.maximumSpeedKmh / 3.6f : CruiseSpeed, CruiseSpeed);
            // Plan far enough ahead to brake for a bend before reaching it.
            for (float distance = BendSampleSpacing; distance <= PlanningDistance; distance += BendSampleSpacing) {
                auto a = flat(sample(distance) - sample(distance - BendSampleSpacing));
                auto b = flat(sample(distance + BendSampleSpacing) - sample(distance));
                float const la = glm::length(a), lb = glm::length(b);
                if (la < .1f || lb < .1f)
                    continue;
                float const turn = std::acos(std::clamp(glm::dot(a, b) / (la * lb), -1.f, 1.f));
                float const curvature = turn / ((la + lb) * .5f);
                float const cornerSpeed = std::sqrt(LateralAcceleration / std::max(curvature, .001f));
                desiredSpeed = std::min(desiredSpeed, std::sqrt(cornerSpeed * cornerSpeed +
                                                                2 * BrakingAcceleration * std::max(0.f, distance - BendSampleSpacing)));
            }
            // Large heading errors need a slow turn, not full throttle toward a
            // target behind the car. Forward clearance also reserves braking room.
            if (glm::dot(delta, facing) < 1.f)
                desiredSpeed = std::min(desiredSpeed, 3.f);
            float const clearance = std::max(0.f, view.clearance[FrontRay] - FrontBumperClearance);
            // The short rangefinders report 5 m when no geometry was hit.
            if (view.clearance[FrontRay] < RangefinderNoHit)
                desiredSpeed = std::min(desiredSpeed, std::sqrt(2 * BrakingAcceleration * clearance));
            controls.brake = speed > desiredSpeed + .6f || view.clearance[FrontRay] <= FrontBumperClearance;
            controls.accelerate = !controls.brake && speed < desiredSpeed;
            if (view.explicitReverseGear && view.currentGear == Gear::REVERSE)
                controls.gear = Gear::GEAR_1;
            return result;
        }
    };
} // namespace OpenNFS
