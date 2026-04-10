#pragma once
#include "AIManeuverGates.h"
#include "AILanePolicy.h"
#include "AITrafficObservation.h"

namespace OpenNFS::NFS4 {
    struct AIManeuverVehicle { float signedSpeed{}, halfLength{}; bool playerVehicle{}; };
    struct AIManeuverParameters {
        AIRoadTargetParameters road;
        float signedSpeed{}, desiredSpeed{}, halfWidth{}, halfLength{};
        int speedClass{}, fieldSize{}, progress{}, roadOrderIndex{};
        int blockingMode{}, racerCount{}, position{};
    };

    // 0x00411fe0 and 0x00411720. Less aggressive driver classes penalize lanes
    // containing slower traffic; higher classes favor blocking eligible rear
    // traffic. Both policies retain the original road and race-start gates.
    inline void ScoreAIManeuvers(AILaneScores &scores, RoadScene const &scene,
                                 AIManeuverParameters const &p, AITrafficObservation const &traffic,
                                 std::span<AIManeuverVehicle const> vehicles) {
        if (RestrictAIManeuvers(scene,p.road,p.signedSpeed,p.halfWidth) ||
            IsAIStartRestricted(p.fieldSize,p.road.reversedRace,p.progress,p.roadOrderIndex)) return;
        auto add = [](int &score, int amount) {
            score = std::bit_cast<std::int32_t>(std::uint32_t(score)+std::uint32_t(amount));
        };
        if (p.speedClass < 3) {
            constexpr unsigned kPassingGroup = 9;
            constexpr double kRowsPerSpeed = 1.0/6, kClosingPenalty = -.5, kDesiredPenalty = -.1;
            constexpr double kNearClosingPenalty = -1.3;
            int const nearRows = int(std::nearbyint(ClassicPhysics::MultiplyOriginalConstant(p.road.roadSpeed,kRowsPerSpeed)));
            for (unsigned lane=0; lane<3; ++lane) {
                auto const &ahead = traffic.ahead[lane];
                if (!ahead.vehicle) continue;
                float const otherSpeed = vehicles[*ahead.vehicle].signedSpeed;
                float const closingSpeed = p.signedSpeed-otherSpeed, desiredDifference = p.desiredSpeed-otherSpeed;
                auto penalize = [&](float difference, double weight) {
                    if (difference > 0)
                        add(scores[kPassingGroup][lane],int(std::nearbyint(ClassicPhysics::MultiplyOriginalConstant(difference,weight))));
                };
                penalize(closingSpeed,kClosingPenalty);
                penalize(desiredDifference,kDesiredPenalty);
                if (ahead.rowDistance < nearRows) {
                    penalize(closingSpeed,kNearClosingPenalty);
                    penalize(desiredDifference,kClosingPenalty);
                }
            }
        } else {
            constexpr unsigned kBlockingGroup = 13;
            constexpr int kBlockingBonus = 15, kMaximumBlockingRows = 13;
            for (unsigned lane=0; lane<3; ++lane) {
                auto const &behind = traffic.behind[lane];
                if (!behind.vehicle || !behind.centered) continue;
                auto const &other = vehicles[*behind.vehicle];
                if (p.blockingMode == 2 && !other.playerVehicle) continue;
                // The original stops examining ALL later lanes at this gate.
                if ((p.blockingMode == 0 || (p.blockingMode == 1 && !other.playerVehicle)) &&
                    p.position < p.racerCount/2) break;
                int const distance = -behind.rowDistance;
                if (distance >= kMaximumBlockingRows) continue;
                float const clearance = (other.halfLength+p.halfLength)+2.5f;
                int const minimumRows = int(ClassicPhysics::MultiplyOriginalConstant(clearance,13.0/60));
                if (distance > minimumRows) add(scores[kBlockingGroup][lane],kBlockingBonus);
            }
        }
    }
}
