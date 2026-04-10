#pragma once
#include "AILanePolicy.h"
#include "AITrafficObservation.h"
#include <span>

namespace OpenNFS::NFS4 {
    // 0x00411ac0 / 0x00411890. A racing-line preference cancels the shoulder
    // score for that candidate. Nearby pursuit clears all shoulder scores.
    inline void ResolveAIShoulderScores(AILaneScores &scores, bool nearbyPursuit) {
        constexpr unsigned kShoulderGroup = 3, kPreferredLaneGroup = 12;
        for (unsigned lane=0; lane<3; ++lane)
            if (nearbyPursuit || scores[kPreferredLaneGroup][lane] != 0) scores[kShoulderGroup][lane] = 0;
    }

    struct AISlowVehicle { unsigned row{}; float signedSpeed{}; };
    // 0x00412150. Zero retains the original "no specified row" sentinel,
    // including when the last qualifying car happens to be on row zero.
    inline unsigned SelectAISlowTrafficRow(float roadSpeed, bool startRestricted,
                                          AITrafficObservation const &traffic, std::span<AISlowVehicle const> vehicles) {
        constexpr double kOwnSpeedThreshold = 10, kOtherSpeedThreshold = 5;
        unsigned row = 0;
        if (roadSpeed < kOwnSpeedThreshold && !startRestricted)
            for (auto const &ahead : traffic.ahead)
                if (ahead.vehicle && vehicles[*ahead.vehicle].signedSpeed < kOtherSpeedThreshold &&
                    ahead.rowDistance > 0 && ahead.rowDistance < 6) row = vehicles[*ahead.vehicle].row;
        return row;
    }

    // 0x004118c0. Called after lane selection; the returned value REPLACES the
    // previous profile-following flag. Both original profile-selector branches
    // have the same behavior because 0x0041c590 ignores that selector.
    inline bool ShouldFollowAIRoadProfile(AILaneScores const &scores, RoadRow const &road,
                                         int currentLane, int selectedLane, float lateralOffset, float profileOffset,
                                         int blockingMode, bool startRestricted, bool oppositeDirection) {
        if (blockingMode == 0 || startRestricted || oppositeDirection) return false;
        constexpr std::array<unsigned,5> kRelevantScoreGroups{7,11,1,5,8};
        std::uint32_t penalty = 0;
        for (unsigned group : kRelevantScoreGroups)
            for (int score : scores[group]) penalty += std::uint32_t(score);
        if (penalty != 0 || RoadLane(road,profileOffset) != selectedLane) return false;
        int const laneChange = selectedLane-currentLane;
        return (profileOffset <= lateralOffset && laneChange != 1) ||
               (profileOffset >= lateralOffset && laneChange != -1);
    }
}
