#include "AIHazardScoring.h"
#include "../../Physics/Shared/OriginalFloat.h"
#include <bit>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    namespace {
        constexpr unsigned kPlacedHazardScore = 5, kMovingHazardScore = 6, kPhysicalObstacleScore = 4;
        constexpr double kHazardSpeedRetention = .9;
        int ForwardRows(unsigned row, unsigned count, AIHazardContext const &context) {
            if (count==0 || row>=count || context.row>=count)
                throw std::out_of_range("NFS4 AI hazard row is outside the track");
            int distance=int(row)-int(context.row);
            int const half=int(count/2);
            if (distance>half) distance-=int(count);
            else if (distance < -half) distance+=int(count);
            return context.oppositeDirection != context.reversedRace ? -distance : distance;
        }
        void AddScore(int &score, int change) {
            score=std::bit_cast<std::int32_t>(std::uint32_t(score)+std::uint32_t(change));
        }
    }

    void ScoreAIPlacedHazards(AILaneScores &scores, float &speed, unsigned rowCount,
        AIHazardContext const &context, std::span<AIPlacedHazard const> hazards) {
        constexpr int kLookaheadRows = 16, kHazardPenalty = -80;
        for (auto const &hazard : hazards) {
            if (!hazard.active) continue;
            int const distance=ForwardRows(hazard.row,rowCount,context);
            if (distance<=0 || distance>=kLookaheadRows) continue;
            int const candidate=hazard.lane-context.lane+1;
            if (candidate<0 || candidate>2) continue;
            AddScore(scores[kPlacedHazardScore][candidate],kHazardPenalty);
            if (candidate==1) speed=ClassicPhysics::MultiplyOriginalConstant(speed,kHazardSpeedRetention);
        }
    }

    void ScoreAIMovingHazards(AILaneScores &scores, RoadScene const &scene,
        AIHazardContext const &context, std::span<AIMovingHazard const> hazards) {
        constexpr int kLookaheadRows = 14, kHazardPenalty = -19;
        for (auto const &hazard : hazards) {
            if (!hazard.active) continue;
            int const distance=ForwardRows(hazard.row,unsigned(scene.rows.size()),context);
            if (distance<=0 || distance>=kLookaheadRows) continue;
            auto const &row=scene.rows[hazard.row];
            // 0x0041e4e0 subtracts the row origin before projecting, including Y.
            Vector3 const delta{hazard.position.x-row.position.x,hazard.position.y-row.position.y,hazard.position.z-row.position.z};
            float const lateral=Dot({row.basis[0],row.basis[1],row.basis[2]},delta);
            int const candidate=RoadLane(row,lateral)-context.lane+1;
            if (candidate>=0 && candidate<3) AddScore(scores[kMovingHazardScore][candidate],kHazardPenalty);
        }
    }

    void ScoreAIPhysicalObstacles(AILaneScores &scores, float &speed, RoadScene const &scene,
        AIHazardContext const &context, std::span<AIPhysicalObstacle const> obstacles) {
        constexpr float kMinimumMassFraction = .5f, kPenaltyPerMassRatio = -19;
        constexpr int kLookaheadRows = 16;
        for (auto const &obstacle : obstacles) {
            if (context.mass*kMinimumMassFraction > obstacle.mass && !context.considerLightObjects) continue;
            int const lane=RoadLane(scene.rows.at(obstacle.row),obstacle.lateralOffset);
            float const massRatio=obstacle.mass*context.inverseMass;
            int const distance=ForwardRows(obstacle.row,unsigned(scene.rows.size()),context);
            if (distance<=0 || distance>=kLookaheadRows) continue;
            int const candidate=lane-context.lane+1;
            if (candidate<0 || candidate>2) continue;
            AddScore(scores[kPhysicalObstacleScore][candidate],int(massRatio*kPenaltyPerMassRatio));
            // Original uses a signed comparison of the float bits here.
            if (candidate==1 && std::bit_cast<std::int32_t>(massRatio)>std::bit_cast<std::int32_t>(.75f))
                speed=ClassicPhysics::MultiplyOriginalConstant(speed,kHazardSpeedRetention);
        }
    }
}
