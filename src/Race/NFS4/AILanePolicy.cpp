#include "AILanePolicy.h"
#include <algorithm>
#include <bit>
#include <cstdint>

namespace OpenNFS::NFS4 {
    namespace {
        int AddScore(int value, int increment) {
            return std::bit_cast<std::int32_t>(std::uint32_t(value)+std::uint32_t(increment));
        }
    }

    // 0x0041d0d0. The original subtracts a half-unit from each radius edge.
    AILaneFootprint CalculateAILaneFootprint(RoadRow const &row, float lateralOffset, float radius) {
        constexpr float kEdgeInset = .5f;
        return {RoadLane(row,lateralOffset), RoadLane(row,(lateralOffset-radius)+kEdgeInset),
                RoadLane(row,(lateralOffset+radius)-kEdgeInset)};
    }

    // 0x004198e0. Preserve the asymmetric outer-lane cases: some add zero.
    void ScoreAITrafficSide(AILaneScores &scores, int lane, bool oppositeDirection,
                            bool reversedRace, int trafficSide, bool disabled) {
        if (disabled) return;
        constexpr int kPreferredSide = 1, kOpposingSide = -3;
        bool const preferRight = oppositeDirection == reversedRace ? trafficSide == 1 : trafficSide == -1;
        auto &side = scores[0];
        if (preferRight) {
            side[0] = AddScore(side[0],lane-1 < 7 ? kOpposingSide : kPreferredSide);
            side[1] = AddScore(side[1],lane < 7 ? kOpposingSide : kPreferredSide);
            if (lane+1 > 6) side[2] = AddScore(side[2],kPreferredSide);
        } else {
            if (lane-1 < 7) side[0] = AddScore(side[0],kPreferredSide);
            side[1] = AddScore(side[1],lane < 7 ? kPreferredSide : kOpposingSide);
            side[2] = AddScore(side[2],lane+1 < 7 ? kPreferredSide : kOpposingSide);
        }
    }

    // 0x0041ab90. Strict comparisons prefer current on a tie, then left.
    int SelectAILane(AILaneScores const &scores, int currentLane) {
        std::array<int,3> total{};
        for (auto const &contributor : scores)
            for (unsigned lane=0;lane<total.size();++lane) total[lane]=AddScore(total[lane],contributor[lane]);
        int selected=currentLane, best=total[1];
        if (best < total[0]) { selected=currentLane-1; best=total[0]; }
        if (best < total[2]) selected=currentLane+1;
        return std::clamp(selected,0,13);
    }

    // 0x0041ad10. Avoidance is added AFTER the edge clamps, not before them.
    float AILaneTargetOffset(RoadRow const &row, int selectedLane, float halfWidth,
                             int avoidanceDirection, bool oppositeDirection) {
        float offset=RoadLaneOffset(row,selectedLane,halfWidth);
        if (avoidanceDirection != 0) {
            if (oppositeDirection) avoidanceDirection=-avoidanceDirection;
            offset=float(avoidanceDirection)*halfWidth+offset;
        }
        return offset;
    }
}
