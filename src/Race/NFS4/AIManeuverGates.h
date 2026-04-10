#pragma once
#include "AIRoadTargets.h"
#include <bit>

namespace OpenNFS::NFS4 {
    // 0x0041de40: holes between the first and last usable mask bits. An empty
    // mask has no internal hole and is handled by other road-availability rules.
    inline bool HasAILaneGap(std::uint32_t mask) {
        if (mask == 0) return false;
        unsigned const first = std::countr_zero(mask), last = 31-std::countl_zero(mask);
        for (unsigned bit=first; bit<last; ++bit)
            if ((mask & (std::uint32_t(1)<<bit)) == 0) return true;
        return false;
    }

    inline bool IsAIRestrictedTrackSection(int track, unsigned row) { // 0x0041d9e0
        return (track == 15 && row >= 1100 && row <= 1485) ||
               (track == 12 && ((row >= 800 && row <= 905) || (row >= 219 && row <= 338))) ||
               (track == 16 && row >= 280 && row <= 380);
    }

    // 0x0041da90. Lookahead follows race/reverse state, but the subsequent road
    // scan follows signed actual speed. Preserve those distinct directions.
    inline bool RestrictAIManeuvers(RoadScene const &scene, AIRoadTargetParameters const &p,
                                   float signedSpeed, float halfWidth) {
        constexpr std::int32_t kMinimumSpeedBits = 0x418f0cb3;
        if (std::bit_cast<std::int32_t>(p.roadSpeed) < kMinimumSpeedBits) return false;
        if (IsAIRestrictedTrackSection(p.track,p.row)) return true;
        auto const count = unsigned(scene.rows.size());
        if (count <= 50 || p.row >= count)
            throw std::invalid_argument("NFS4 maneuver scan requires more than fifty road rows");
        unsigned const target = SpeedBasedAIRoadTarget(p,count,3,6,21);
        auto const &start = scene.rows[p.row];
        auto const &end = scene.rows[target];
        float const similarity = (start.basis[6]*end.basis[6]+start.basis[7]*end.basis[7])+start.basis[8]*end.basis[8];
        constexpr double kMinimumDirectionSimilarity = .5;
        if (similarity < kMinimumDirectionSimilarity) return true;
        int const scanRows = std::clamp(int(std::nearbyint(ClassicPhysics::MultiplyOriginalConstant(p.roadSpeed*6,1.0/6))),1,50);
        int const direction = signedSpeed > 0 ? 1 : -1;
        constexpr float kVehicleWidthClearance = 2.5f;
        for (int step=0; step<scanRows; ++step) {
            auto const &row = scene.rows[OffsetAIRoadRow(p.row,direction*step,count)];
            float const width = float(row.rightLaneCount)*row.rightLaneWidth+float(row.leftLaneCount)*row.leftLaneWidth;
            if (width < halfWidth*kVehicleWidthClearance ||
                row.leftLaneCount+row.rightLaneCount < start.leftLaneCount+start.rightLaneCount ||
                HasAILaneGap(row.laneMask)) return true;
        }
        return false;
    }

    // 0x0041dd20. car+0x1f4 is refreshed by the shared road ordering pass,
    // separately from race position; it contributes eighteen rows per index.
    inline bool IsAIStartRestricted(int fieldSize, bool reversedRace, int progress, int roadOrderIndex, int extraRows=0) {
        constexpr int kSmallFieldRows = 65, kMediumFieldRows = 260, kLargeFieldRows = 520;
        constexpr int kReverseReduction = 33, kRowsPerRoadIndex = 18;
        int threshold = fieldSize < 2 ? kSmallFieldRows : fieldSize < 5 ? kMediumFieldRows : kLargeFieldRows;
        if (reversedRace) threshold -= kReverseReduction;
        auto const actual = std::bit_cast<std::int32_t>(std::uint32_t(roadOrderIndex)*kRowsPerRoadIndex+std::uint32_t(progress));
        auto const limit = std::bit_cast<std::int32_t>(std::uint32_t(threshold)+std::uint32_t(extraRows));
        return actual <= limit;
    }
}
