#pragma once

#include "../../Physics/NFS4/NFS4RoadGeometry.h"
#include "../../Physics/Shared/OriginalFloat.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <span>

namespace OpenNFS::NFS4 {
    struct AIRoadTargetParameters {
        unsigned row{};
        float roadSpeed{}, lateralOffset{};
        bool oppositeDirection{}, reversedRace{}, reversing{};
        int track{};
        Vector3 position{}, roadRight{};
    };

    // Original row arithmetic wraps once. Valid tracks exceed the lookahead.
    inline unsigned OffsetAIRoadRow(unsigned row, int offset, unsigned count) {
        int result = int(row)+offset;
        if (result < 0) result += int(count);
        else if (result >= int(count)) result -= int(count);
        return unsigned(result);
    }

    // 0x0041ca10. FISTP uses the game's nearest-even rounding mode.
    inline unsigned SpeedBasedAIRoadTarget(AIRoadTargetParameters const &p, unsigned rowCount,
                                          float seconds, int minimumRows, int maximumRows) {
        if (minimumRows < 0 || maximumRows < minimumRows || unsigned(maximumRows) >= rowCount || p.row >= rowCount)
            throw std::invalid_argument("NFS4 AI lookahead requires a valid row and bounds shorter than the track");
        constexpr double kRowsPerUnit = 1.0/6;
        float const distance = ClassicPhysics::MultiplyOriginalConstant(p.roadSpeed*seconds,kRowsPerUnit);
        int steps = std::clamp(int(std::nearbyint(distance)),minimumRows,maximumRows);
        if (p.reversing) steps = -steps;
        if (p.oppositeDirection != p.reversedRace) steps = -steps;
        return OffsetAIRoadRow(p.row,steps,rowCount);
    }

    // 0x0041b2d0. Scan from four rows ahead toward the speed-based endpoint,
    // stopping when the horizontal road directions differ sufficiently.
    inline unsigned SelectAIRoadTarget(RoadScene const &scene, AIRoadTargetParameters const &p) {
        constexpr float kLookaheadSeconds = 1.7f;
        constexpr int kMinimumRows = 4, kMaximumRows = 20;
        constexpr double kDirectionSimilarity = .6;
        auto const count = unsigned(scene.rows.size());
        unsigned const endpoint = SpeedBasedAIRoadTarget(p,count,kLookaheadSeconds,kMinimumRows,kMaximumRows);
        if (p.track == 10 && p.row >= 549 && p.row <= 565) return endpoint;
        int const direction = p.oppositeDirection == p.reversedRace ? 1 : -1;
        unsigned selected = OffsetAIRoadRow(p.row,direction*kMinimumRows,count);
        float similarity = 1;
        auto const &start = scene.rows[p.row].basis;
        while (selected != endpoint && std::abs(similarity) > kDirectionSimilarity) {
            selected = OffsetAIRoadRow(selected,direction,count);
            auto const &next = scene.rows[selected].basis;
            similarity = start[6]*next[6]+start[8]*next[8];
        }
        return selected;
    }

    // 0x0041b7e0; also the common vector calculation in 0x0041b6d0.
    inline Vector3 OffsetAIRoadTarget(RoadScene const &scene, AIRoadTargetParameters const &p, unsigned row) {
        auto const &target = scene.rows.at(row).position;
        return {(target.x+p.roadRight.x*p.lateralOffset)-p.position.x,
                (target.y+p.roadRight.y*p.lateralOffset)-p.position.y,
                (target.z+p.roadRight.z*p.lateralOffset)-p.position.z};
    }

    // 0x0041b6d0 includes the original track-10 correction for negative offsets.
    inline Vector3 NormalAIRoadTarget(RoadScene const &scene, AIRoadTargetParameters p) {
        unsigned const row = SelectAIRoadTarget(scene,p);
        if (p.track == 10 && row > 516 && row < 528 && p.lateralOffset < 0) p.lateralOffset += -10;
        return OffsetAIRoadTarget(scene,p,row);
    }

    struct AIRoadProfile {
        std::span<float const> offsets;
        std::span<std::uint8_t const> lanes;
        bool disabled{};
    };
    // 0x0041b400. The upper lane nibble marks usable target rows. Profile
    // disabled mode makes every row usable and supplies zero lateral offset.
    inline Vector3 ProfileAIRoadTarget(RoadScene const &scene, AIRoadTargetParameters p,
                                      float currentLateralOffset, AIRoadProfile const &profile) {
        auto const count = unsigned(scene.rows.size());
        if (!profile.disabled && (profile.offsets.size()!=count || profile.lanes.size()!=count))
            throw std::invalid_argument("NFS4 AI road profile must cover every road row");
        unsigned selected = SelectAIRoadTarget(scene,p);
        float const currentProfile = profile.disabled ? 0 : profile.offsets[p.row];
        int const offsetError = int(std::nearbyint(currentLateralOffset-currentProfile));
        int const maximumRows = std::max(std::abs(offsetError)*2,4);
        if (unsigned(maximumRows) >= count)
            throw std::invalid_argument("NFS4 AI profile offset exceeds the track lookahead range");
        int const direction = p.oppositeDirection == p.reversedRace ? 1 : -1;
        unsigned const forwardDistance = selected >= p.row ? selected-p.row : selected+count-p.row;
        if (unsigned(maximumRows) <= forwardDistance)
            selected = OffsetAIRoadRow(p.row,direction*maximumRows,count);
        unsigned visited = 0;
        while (!profile.disabled && (profile.lanes[selected] >> 4) == 0) {
            if (++visited >= count)
                throw std::invalid_argument("NFS4 AI road profile has no usable target rows");
            selected = OffsetAIRoadRow(selected,direction,count);
        }
        p.lateralOffset = profile.disabled ? 0 : profile.offsets[selected];
        return OffsetAIRoadTarget(scene,p,selected);
    }
}
