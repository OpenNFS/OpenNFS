#include "AITrafficScoring.h"
#include "../../Physics/Shared/OriginalFloat.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    namespace {
        constexpr unsigned kAdjacentTrafficScore = 1;
        constexpr unsigned kOpposingTrafficScore = 7;
        constexpr unsigned kSlowerTrafficScore = 8;
        void AddPenalty(int &score, int penalty) {
            score=std::bit_cast<std::int32_t>(std::uint32_t(score)+std::uint32_t(penalty));
        }
    }

    void ScoreAIClosingTraffic(AILaneScores &scores, AITrafficObservation const &traffic,
        std::span<float const> speeds, float signedRoadSpeed, float desiredSpeed) {
        constexpr float kMinimumRelativeSpeed = 1;
        constexpr float kSaturatedSpeedDifference = 3;
        constexpr int kFollowingRows = 10, kFullPenaltyRows = 5;
        constexpr int kOpposingPenalty = -35, kFollowingPenalty = -8;
        constexpr float kDistancePerRow = 6, kOpposingTimeScale = .125f;
        for (unsigned lane=0;lane<traffic.ahead.size();++lane) {
            auto const &neighbor=traffic.ahead[lane];
            if (!neighbor.vehicle) continue;
            if (*neighbor.vehicle >= speeds.size()) throw std::out_of_range("NFS4 AI neighbor has no road speed");
            float const otherSpeed=speeds[*neighbor.vehicle];
            int penalty;
            unsigned contribution;
            if ((otherSpeed < 0) == (signedRoadSpeed < 0)) {
                float const closingSpeed=std::abs(desiredSpeed)-std::abs(otherSpeed);
                if (closingSpeed <= 0 || neighbor.rowDistance >= kFollowingRows) continue;
                penalty=kFollowingPenalty;
                if (closingSpeed < kSaturatedSpeedDifference) {
                    constexpr float kClosingSpeedScale = -5;
                    constexpr double kClosingSpeedDivisor = 1.0/3;
                    float const scaled=ClassicPhysics::MultiplyOriginalConstant(closingSpeed*kClosingSpeedScale,kClosingSpeedDivisor);
                    penalty=int(std::nearbyint(scaled-.5f))-3;
                }
                penalty+=std::max(0,neighbor.rowDistance-kFullPenaltyRows);
                contribution=kSlowerTrafficScore;
            } else {
                float const relativeSpeed=signedRoadSpeed-otherSpeed;
                if (std::abs(relativeSpeed) <= kMinimumRelativeSpeed) continue;
                float const distance=float(neighbor.rowDistance)*kDistancePerRow;
                float const time=distance/relativeSpeed;
                float const scaled=(time*float(kOpposingPenalty))*kOpposingTimeScale;
                penalty=kOpposingPenalty-int(std::nearbyint(scaled-.5f));
                contribution=kOpposingTrafficScore;
            }
            if (!neighbor.centered) penalty/=2; // Signed integer division truncates toward zero.
            if (penalty < 0) AddPenalty(scores[contribution][lane],penalty);
        }
    }

    void ScoreAIAdjacentTraffic(AILaneScores &scores, AITrafficObservation const &traffic) {
        constexpr int kAdjacentRows = 2, kAdjacentPenalty = -4;
        for (unsigned lane : {0u,2u})
            if (traffic.ahead[lane].vehicle && traffic.ahead[lane].rowDistance < kAdjacentRows)
                AddPenalty(scores[kAdjacentTrafficScore][lane],kAdjacentPenalty);
    }
}
