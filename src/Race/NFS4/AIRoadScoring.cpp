#include "AIRoadScoring.h"
#include "AIRoadTargets.h"
#include <bit>

namespace OpenNFS::NFS4 {
    namespace {
        constexpr unsigned kNarrowingScore = 2, kShoulderScore = 3, kAvailabilityScore = 4;
        constexpr int kMergeReward = 40, kBlockedPenalty = -200, kUnavailableAheadPenalty = -65;
        constexpr int kShoulderPenalty = -30, kNarrowShoulderPenalty = -80;
        void AddScore(int &score, int change) {
            score=std::bit_cast<std::int32_t>(std::uint32_t(score)+std::uint32_t(change));
        }
        bool InteriorLane(RoadRow const &row, int lane) {
            return lane >= 7-row.leftLaneCount && lane <= 6+row.rightLaneCount;
        }
    }

    void ScoreAIRoadLanes(AILaneScores &scores, int &avoidance,
                          RoadScene const &scene, AIRoadLaneContext const &context) {
        auto const &current=scene.rows.at(context.row);
        auto const &target=scene.rows.at(context.targetRow);
        int const lane=context.lane;
        if (context.specialVehicle && !context.reversedRace && context.track==16 &&
            context.row>=295 && context.row<=360) {
            AddScore(scores[kNarrowingScore][0],-kMergeReward);
        } else if (!InteriorLane(target,lane) && InteriorLane(current,lane)) {
            AddScore(scores[kNarrowingScore][lane < 7 ? 2 : 0],kMergeReward);
        }

        if (context.row != context.targetRow) {
            constexpr unsigned kMaximumScanRows = 19;
            if (scene.rows.size() <= kMaximumScanRows)
                throw std::invalid_argument("NFS4 AI availability scan requires more than nineteen rows");
            std::array<unsigned,kMaximumScanRows> ahead;
            unsigned count=0;
            int const direction=context.oppositeDirection != context.reversedRace ? -1 : 1;
            for (unsigned step=1;step<=kMaximumScanRows;++step) {
                unsigned const row=OffsetAIRoadRow(context.row,direction*int(step),unsigned(scene.rows.size()));
                if (row==context.targetRow) break; // Endpoint itself is excluded.
                ahead[count++]=row;
            }
            for (unsigned candidate=0;candidate<3;++candidate) {
                int const candidateLane=lane+int(candidate)-1;
                if (!RoadLaneAvailable(current,candidateLane)) {
                    AddScore(scores[kAvailabilityScore][candidate],kBlockedPenalty);
                    avoidance=candidate==0 ? 1 : candidate==2 ? -1 : 0;
                    break; // Original skips all later candidates in this case.
                }
                for (unsigned index=0;index<count;++index) {
                    if (!RoadLaneAvailable(scene.rows[ahead[index]],candidateLane)) {
                        AddScore(scores[kAvailabilityScore][candidate],kUnavailableAheadPenalty);
                        break;
                    }
                }
            }
            // Original track-specific exclusions; retain their strict row bounds.
            auto penalize=[&](unsigned candidate) { AddScore(scores[kAvailabilityScore][candidate],kUnavailableAheadPenalty); };
            if (context.track==15 && ((context.row>1199 && context.row<1261) || (context.row>1417 && context.row<1455))) {
                if (lane==3 || lane==5) penalize(2);
                if (lane==5 || lane==7) penalize(0);
            }
            if (context.specialVehicle && context.track==10 && context.reversedRace && context.row>520 && context.row<541) {
                if (lane>=5 && lane<=7) penalize(unsigned(7-lane));
            }
            if (context.specialVehicle && context.track==16 && !context.reversedRace && context.row>295 && context.row<321) {
                if (lane>=6) penalize(2);
                if (lane>=7) penalize(1);
            }
        }

        int const leftEdge=6-current.leftLaneCount, rightEdge=7+current.rightLaneCount;
        float const leftMargin=current.leftWall-float(current.leftLaneCount)*current.leftLaneWidth;
        float const rightMargin=current.rightWall-float(current.rightLaneCount)*current.rightLaneWidth;
        for (unsigned candidate=0;candidate<3;++candidate) {
            int const candidateLane=lane+int(candidate)-1;
            if (candidateLane==leftEdge || candidateLane==rightEdge) {
                // Adjacent candidates use their respective margin even if that
                // candidate happens to be on the opposite edge of the road.
                float const margin=candidate==0 ? leftMargin : candidate==2 ? rightMargin : lane<7 ? leftMargin : rightMargin;
                AddScore(scores[kShoulderScore][candidate],margin < context.halfWidth ? kNarrowShoulderPenalty : kShoulderPenalty);
            }
            if (candidateLane < leftEdge || candidateLane > rightEdge)
                AddScore(scores[kShoulderScore][candidate],kBlockedPenalty);
        }
    }
}
