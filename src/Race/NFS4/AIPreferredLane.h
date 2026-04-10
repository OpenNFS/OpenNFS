#pragma once
#include "AILanePolicy.h"
#include "AIRoadTargets.h"
#include "AISpeedPolicy.h"
#include <bit>

namespace OpenNFS::NFS4 {
    struct AIPreferredLaneParameters {
        unsigned row{};
        int progress{}, currentLane{};
        AIDriverSpeedTraits driver;
        bool oppositeDirection{}, reversedRace{}, playerVehicle{}, remoteVehicle{};
    };

    // 0x00411b30 and 0x0041c550. The profile's upper nibble supplies the
    // preferred lane four rows ahead. Zero means no racing-line preference.
    inline void ScoreAIPreferredLane(AILaneScores &scores, RoadScene const &scene,
                                    AIRoadProfile const &profile, AIPreferredLaneParameters const &p) {
        if (p.oppositeDirection || p.progress <= 0) return;
        constexpr unsigned kLookaheadRows = 4, kPreferredLaneGroup = 12;
        if (scene.rows.size() <= kLookaheadRows || p.row >= scene.rows.size() ||
            (!profile.disabled && profile.lanes.size() != scene.rows.size()))
            throw std::invalid_argument("NFS4 preferred-lane policy requires a complete road profile");
        unsigned const target = OffsetAIRoadRow(p.row,p.reversedRace ? -int(kLookaheadRows) : int(kLookaheadRows),
                                               unsigned(scene.rows.size()));
        int lane = profile.disabled ? 7 : profile.lanes[target] >> 4;
        if (lane == 0) return;
        constexpr int kPlayerPreference = 2, kLowSkillPreference = 6, kNormalPreference = 10, kStrongPreference = 12;
        int preference;
        if (p.playerVehicle && !p.remoteVehicle) {
            auto const &road = scene.rows[target];
            int const minimumLane = 7-road.leftLaneCount, maximumLane = 6+road.rightLaneCount;
            // The executable loops forever if decrementing to lane seven cannot
            // reach an interior lane. Reject that malformed input explicitly.
            if (lane < minimumLane || (lane > maximumLane && maximumLane < 7))
                throw std::invalid_argument("NFS4 player preferred lane cannot reach the road interior");
            lane = std::min(lane,maximumLane);
            preference = kPlayerPreference;
        } else {
            preference = ResolveAISkill(p.driver) == 0 ? kLowSkillPreference :
                         p.driver.speedClass > 2 ? kStrongPreference : kNormalPreference;
        }
        unsigned const candidate = lane < p.currentLane ? 0 : lane == p.currentLane ? 1 : 2;
        auto &score = scores[kPreferredLaneGroup][candidate];
        score = std::bit_cast<std::int32_t>(std::uint32_t(score)+std::uint32_t(preference));
    }
}
