#include "NFS4Recovery.h"
#include <bit>
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    float RoadLaneOffset(RoadRow const &row, int lane, float edgeMargin) {
        bool const edge = lane == 6 - row.leftLaneCount || lane == 7 + row.rightLaneCount;
        float offset;
        if (lane < 7) {
            offset = float(-(6 - lane)) * row.leftLaneWidth - (edge ? edgeMargin : row.leftLaneWidth * .5f);
        } else {
            offset = float(lane - 7) * row.rightLaneWidth + (edge ? edgeMargin : row.rightLaneWidth * .5f);
        }
        if (row.rightWall - edgeMargin < offset) offset = row.rightWall - edgeMargin;
        if (offset < edgeMargin - row.leftWall) offset = edgeMargin - row.leftWall;
        return offset;
    }

    int RoadLane(RoadRow const &row, float lateralOffset) {
        float const width = lateralOffset < 0 ? row.leftLaneWidth : row.rightLaneWidth;
        if (!std::isfinite(width) || width < 0 || !std::isfinite(lateralOffset))
            throw std::invalid_argument("Invalid NFS4 lane width or lateral offset");
        float const tableIndex = std::nearbyint(width * 4.0f);
        if (tableIndex >= 80) throw std::invalid_argument("NFS4 lane width exceeds original reciprocal table");
        // 0x0041d3c0 builds 80 reciprocals of quarter-unit widths; entry 0 is 0.
        float const reciprocal = tableIndex == 0 ? 0 : 1.0f / (tableIndex * .25f);
        int const centerLane = lateralOffset < 0 ? 6 : 7;
        float const centered = lateralOffset < 0 ? width * .5f + lateralOffset : lateralOffset - width * .5f;
        float const lane = float(centerLane) + std::nearbyint(centered * reciprocal);
        return static_cast<int>(std::clamp(lane, 0.0f, 13.0f));
    }

    bool RoadLaneAvailable(RoadRow const &row, int lane) {
        int const bit = 15 - (lane < -1 ? 0 : lane >= 14 ? 15 : lane + 1);
        return (row.laneMask & (1u << bit)) != 0;
    }

    bool RecoveryPositionClear(RoadScene const &scene, unsigned rowIndex,
        float lateralOffset, float longitudinalOffset, std::span<RecoveryOccupant const> occupants) {
        auto const &row = scene.rows.at(rowIndex);
        int const lane = RoadLane(row, lateralOffset);
        if (!RoadLaneAvailable(row, lane)) return false;
        for (auto const &occupant : occupants) {
            if (!occupant.active || occupant.self || std::abs(occupant.lane - lane) > 1) continue;
            unsigned const previous = occupant.row == 0 ? static_cast<unsigned>(scene.rows.size() - 1) : occupant.row - 1;
            unsigned const next = occupant.row + 1 == scene.rows.size() ? 0 : occupant.row + 1;
            if (rowIndex == occupant.row || rowIndex == previous || rowIndex == next) return false;
        }
        Vector3 const point{
            (row.basis[0] * lateralOffset + row.basis[6] * longitudinalOffset) + row.position.x,
            (row.basis[1] * lateralOffset + row.basis[7] * longitudinalOffset) + row.position.y,
            (row.basis[2] * lateralOffset + row.basis[8] * longitudinalOffset) + row.position.z};
        RoadContact contact;
        contact.row = rowIndex;
        contact.block = rowIndex / 8;
        if (!QueryRoad(scene, point, contact)) return false;
        auto const &polygon = scene.blocks.at(contact.block).polygons.at(contact.polygon);
        unsigned const surface = polygon.flags & 31;
        constexpr unsigned kRoadsideAndWallFlags = 0xc0;
        constexpr double kMinimumResetNormalY = .8;
        return !(polygon.flags & kRoadsideAndWallFlags) && surface != 0 && surface != 14 &&
               double(contact.normal.y) >= kMinimumResetNormalY;
    }

    RecoveryPosition FindRecoveryPosition(RoadScene const &scene, unsigned initialRow,
        RecoverySearchParameters const &p, std::span<RecoveryOccupant const> occupants) {
        if (initialRow >= scene.rows.size()) throw std::invalid_argument("Invalid NFS4 recovery start row");
        constexpr unsigned kSearchRows = 5;
        unsigned rowIndex = initialRow;
        Vector3 offset = p.firstRowOffset;
        for (unsigned attempt = 0; attempt < kSearchRows; ++attempt) {
            auto const &row = scene.rows.at(rowIndex);
            for (int lane = 0; lane < std::max(row.leftLaneCount, row.rightLaneCount); ++lane) {
                // The original uses <= for each side despite the strict upper
                // bound above. Preserve the extra candidate on the shorter side.
                if (lane <= row.rightLaneCount) {
                    offset.x = row.rightLaneWidth * .5f + float(lane) * row.rightLaneWidth;
                    if (RecoveryPositionClear(scene, rowIndex, offset.x, offset.z, occupants))
                        return {rowIndex, offset, p.reversePlacement, false};
                }
                if (lane <= row.leftLaneCount) {
                    offset.x = -float(lane) * row.leftLaneWidth - row.leftLaneWidth * .5f;
                    if (RecoveryPositionClear(scene, rowIndex, offset.x, offset.z, occupants))
                        return {rowIndex, offset, p.reversePlacement, false};
                }
            }
            rowIndex = p.reverseSearch ? (rowIndex == 0 ? unsigned(scene.rows.size()-1) : rowIndex-1) :
                                        (rowIndex+1 == scene.rows.size() ? 0 : rowIndex+1);
            offset = {};
        }
        // A failed search falls back to the starting row, not the last row visited.
        return {initialRow, {p.fallbackLateralOffset,0,0}, p.reversePlacement, true};
    }

    void PlaceRecoveryBody(RoadBodyState &body, RoadPreparationState &prepared, RoadStepState &road,
        RoadScene const &scene, RecoveryPosition const &placement, bool active, bool weatherEnabled, int trackWeather) {
        auto const &row = scene.rows.at(placement.row);
        auto &contact = prepared.contact;
        contact.row = placement.row;
        contact.block = placement.row / 8;
        contact.polygon = -1;
        contact.rowChanged = contact.polygonChanged = false;
        contact.outsideSide = 0;
        // 0x00439350 preserves cached query position, normal and forward.
        prepared.frame.basis = row.basis;
        for (unsigned column = 0; column < 3; ++column) {
            auto *axis = prepared.frame.basis.data() + column * 3;
            float const length = std::sqrt((axis[0]*axis[0] + axis[1]*axis[1]) + axis[2]*axis[2]);
            if (length != 0) {
                float const inverse = 1.0f / length;
                for (unsigned i = 0; i < 3; ++i) axis[i] *= inverse;
            }
        }
        road.roadOffset = placement.offset.x;
        auto const offset = Transform(placement.offset, prepared.frame.basis);
        body.position = {row.position.x + offset.x, row.position.y + offset.y, row.position.z + offset.z};
        prepared.lastRoadPosition = body.position;
        PrepareRoad(prepared,scene,body.position,active,weatherEnabled,trackWeather);
        if (active) RefreshRoadFrame(prepared,scene);
        body.basis = prepared.frame.basis;
        if (placement.reversed)
            for (unsigned i : {0u,1u,2u,6u,7u,8u}) body.basis[i] = -body.basis[i];
        road.handlingFrame = body.basis;
        body.normalInBody = {0,1,0};
        road.roadHeight = row.position.y;
        auto const &basis = prepared.frame.basis;
        body.clearance = RoadClearance(body,scene,contact,prepared.frame.point,{basis[3],basis[4],basis[5]});
        body.position.y -= body.clearance;
        body.clearance = 0;
        prepared.surfaceFlags = contact.polygon < 0 ? 1 : scene.blocks.at(contact.block).polygons.at(contact.polygon).flags;
        prepared.surface = prepared.surfaceFlags & 31;
    }

    bool UpdateRolloverRecovery(int &countdown, RoadBodyState &body, RolloverRecoveryConditions const &c) {
        // These comparisons are signed integer comparisons of float storage in
        // the original, including its behavior for signed zero and NaN payloads.
        auto below = [](float value, float threshold) {
            return std::bit_cast<std::int32_t>(value) < std::bit_cast<std::int32_t>(threshold);
        };
        constexpr float kAngularDamping = 1.0f / 64.0f;
        constexpr float kUprightClearThreshold = std::bit_cast<float>(0x3f666667u);
        constexpr int kRecoveryTicks = 700, kShortPlayerRecoveryTicks = 175;
        if (countdown > 0) {
            if (below(body.normalInBody.y, .1f) || !c.playerVehicle) --countdown;
            if (!c.hasRoadPolygon || c.polygonSurface == 0 || c.polygonSurface == 14) countdown -= 2;
            if (below(body.clearance, 5.0f) && c.airborneTicks == 0 && below(body.normalInBody.y, .5f)) {
                auto &angular = body.angularVelocity;
                angular.x -= angular.x * kAngularDamping;
                angular.y -= angular.y * kAngularDamping;
                angular.z -= kAngularDamping * angular.z;
            }
            if (std::abs(body.velocity.y) + body.planarSpeed < 1.0f && c.airborneTicks == 0) countdown -= 8;
            if (c.playerVehicle && c.throttle > 200 && below(body.normalInBody.y, .1f)) --countdown;
            if (c.forceNetworkReset) countdown = 0;
            if (countdown <= 0) {
                countdown = 0;
                if (!c.disableAutomaticReset) return !c.remoteResetSuppressed;
            }
        }
        if (below(body.normalInBody.y, .75f) || c.bodySurface == 0 || c.bodySurface == 14) {
            if (countdown < 1) countdown = c.playerVehicle && c.shortPlayerDelay ? kShortPlayerRecoveryTicks : kRecoveryTicks;
        } else if (c.airborneTicks == 0 && !below(body.normalInBody.y, kUprightClearThreshold)) {
            countdown = 0;
        }
        return false;
    }
}
