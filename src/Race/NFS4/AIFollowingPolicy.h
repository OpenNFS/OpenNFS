#pragma once
#include "AILanePolicy.h"
#include "AITrafficObservation.h"
#include "../../Physics/Shared/OriginalFloat.h"
#include <algorithm>
#include <bit>

namespace OpenNFS::NFS4 {
    struct AIFollowingVehicle {
        float signedSpeed{}, absoluteSpeed{}, halfLength{};
        bool priority{}, typeTwo{}; // Original flags 0x20 and 0x02.
    };
    struct AIFollowingParameters {
        AIFollowingVehicle self;
        float desiredSpeed{};
        int speedClass{}, drivingStyle{}, followState{};
        std::optional<std::size_t> followTarget;
    };

    // 0x00411470. Only the nearest vehicle in the current lane moderates speed.
    inline float AdjustAIFollowingSpeed(AIFollowingParameters const &p, AITrafficObservation const &traffic,
                                       std::span<AIFollowingVehicle const> vehicles) {
        using ClassicPhysics::MultiplyOriginalConstant;
        auto const &ahead = traffic.ahead[1];
        if (!ahead.vehicle) return p.desiredSpeed;
        auto const &other = vehicles[*ahead.vehicle];
        if (other.priority || (p.followState != 0 && p.followTarget == ahead.vehicle) ||
            (other.signedSpeed < 0) != (p.self.signedSpeed < 0)) return p.desiredSpeed;

        constexpr double kLengthToRows = 13.0/60;
        constexpr float kFollowingMargin = 2.5f, kCloseSpeedScale = .9f;
        float const combinedLength = p.self.halfLength+other.halfLength;
        int const minimumRows = std::max(1,int(MultiplyOriginalConstant(combinedLength,kLengthToRows)));
        if (ahead.rowDistance < minimumRows) return p.desiredSpeed;
        int const closeRows = int(MultiplyOriginalConstant(combinedLength+kFollowingMargin,kLengthToRows));
        if (ahead.rowDistance <= closeRows) {
            if (other.typeTwo || p.speedClass < 3) return other.signedSpeed*kCloseSpeedScale;
            if (p.speedClass < 5) return other.signedSpeed;
        }

        float const closingSpeed = p.self.absoluteSpeed-other.absoluteSpeed;
        if (closingSpeed <= 0) return p.desiredSpeed;
        float const followingDistance = p.speedClass == 0 ? 32.f : p.speedClass == 1 ? 24.f :
                                        p.speedClass >= 3 && p.speedClass <= 5 ? 12.f : 20.f;
        float const responseDistance = followingDistance+closingSpeed;
        constexpr float kRowSpacing = 6;
        float const separation = float(ahead.rowDistance)*kRowSpacing;
        if (separation > responseDistance) return p.desiredSpeed;
        float response = 1-separation/responseDistance;
        if (p.drivingStyle == 1) response *= .75f;
        if (p.drivingStyle == 0) response *= .5f;
        float const reduction = closingSpeed*response;
        return p.desiredSpeed > 0 ? p.desiredSpeed-reduction : p.desiredSpeed+reduction;
    }

    // 0x00411e20. Nearby rear traffic blocks an adjacent lane before the front
    // vehicle is considered. Rear traffic in the current lane is ignored here.
    inline void ScoreAIClearance(AILaneScores &scores, float halfLength, AITrafficObservation const &traffic,
                                std::span<AIFollowingVehicle const> vehicles) {
        constexpr unsigned kOpenLaneGroup = 10, kClearanceGroup = 11;
        constexpr int kOpenLaneBonus = 5, kRearPenalty = -18;
        auto add = [](int &score, int amount) {
            score = std::bit_cast<std::int32_t>(std::uint32_t(score)+std::uint32_t(amount));
        };
        for (unsigned lane=0; lane<3; ++lane) {
            auto const &behind = traffic.behind[lane];
            if (lane != 1 && behind.vehicle) {
                float const length = (halfLength+vehicles[*behind.vehicle].halfLength)+2.5f;
                int const clearanceRows = int(ClassicPhysics::MultiplyOriginalConstant(length,13.0/60));
                if (-behind.rowDistance <= clearanceRows) {
                    add(scores[kClearanceGroup][lane],kRearPenalty);
                    continue;
                }
            }
            auto const &ahead = traffic.ahead[lane];
            if (!ahead.vehicle) add(scores[kOpenLaneGroup][lane],kOpenLaneBonus);
            else {
                int penalty = ahead.rowDistance < 3 ? -12 : -6;
                if (!ahead.centered) penalty /= 2;
                add(scores[kClearanceGroup][lane],penalty);
            }
        }
    }

    // 0x00411f30. The driver clears this request at the beginning of its step;
    // this stage only sets it, retaining requests from earlier policies.
    inline bool RequestAICloseFollowing(bool requested, AIFollowingParameters const &p,
                                       AITrafficObservation const &traffic, bool reversing, bool disabled) {
        if (p.speedClass > 2 && p.followState > 0 && !reversing && p.followTarget && !disabled)
            for (auto const &ahead : traffic.ahead)
                if (ahead.vehicle == p.followTarget && ahead.rowDistance >= 0 && ahead.rowDistance < 6) return true;
        return requested;
    }
}
