#pragma once

#include "NFS3RoadGeometry.h"
#include <NFS3/CollisionData.h>
#include <bit>
#include <unordered_map>

namespace OpenNFS::NFS3 {
    inline std::vector<RoadRow> RoadsFromTrack(LibOpenNFS::NFS3::CollisionData const &data) {
        std::vector<RoadRow> rows(data.virtualRoad.size());
        for (std::size_t i = 0; i < rows.size(); ++i) {
            auto const &source = data.virtualRoad[i];
            auto &row = rows[i];
            row.center = {source.refPt.x, source.refPt.y, source.refPt.z};
            row.wallFlags = static_cast<std::uint8_t>(source.unknown >> 16);
            row.leftLimit = source.leftWall / 65536.0f;
            row.rightLimit = source.rightWall / 65536.0f;
            if (i < data.ceilingHeights.size())
                row.ceilingHeight = data.ceilingHeights[i];
            for (unsigned axis = 0; axis < 3; ++axis) {
                row.frame[axis] = source.right[axis] / 128.0f;
                row.frame[3 + axis] = source.normal[axis] / 128.0f;
                row.frame[6 + axis] = source.forward[axis] / 128.0f;
            }
        }
        std::unordered_map<std::uint16_t, std::shared_ptr<bool>> brokenObjects;
        for (auto const &block : data.blocks) {
            auto obstacles = std::make_shared<std::vector<TrackObstacle>>();
            for (auto const &object : block.objectReferences) {
                int radius = std::bit_cast<std::int16_t>(object.unknown1);
                auto const type = static_cast<std::uint8_t>(object.unknown3);
                if ((type & 15) == 1)
                    radius >>= 1;
                if ((type & 15) == 2)
                    radius = std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(radius * 2));
                auto &broken = brokenObjects[object.globalno];
                if (!broken)
                    broken = std::make_shared<bool>(false);
                obstacles->push_back(
                    {{object.pt.x / 65536.0f, object.pt.y / 65536.0f, object.pt.z / 65536.0f}, radius / 256.0f, type, broken});
            }
            for (std::size_t index = 0; index < block.positions.size(); ++index) {
                auto &row = rows.at(block.firstPosition + index);
                row.obstacles = obstacles;
                auto const &position = block.positions[index];
                row.extraNeighbours = {position.extraNeighbor1, position.extraNeighbor2};
                for (unsigned j = 0; j < position.nPolygons; ++j) {
                    auto const polygonIndex = position.polygon + j;
                    auto const &polygon = block.polygons[4].at(polygonIndex);
                    auto const &metadata = block.polygonRoad.at(polygonIndex);
                    auto const &raw = block.roadFrames.at(metadata.vroadEntry);
                    RoadPolygon road;
                    road.flags = metadata.flags;
                    constexpr unsigned collisionOrder[4]{1, 0, 3, 2}; // 0x0041e6a0
                    for (unsigned v = 0; v < 4; ++v) {
                        auto const &source = block.vertices.at(polygon.vertex[collisionOrder[v]]);
                        road.vertices[v] = {source.x, source.y, source.z};
                    }
                    // Disk member names predate recovery of 0x00420230. The
                    // original consumes the six signed words in stored order.
                    auto fixed = [](std::uint16_t v) { return static_cast<std::int32_t>(std::bit_cast<std::int16_t>(v)) * 2; };
                    FixedVector3 const normal{fixed(raw.xNorm), fixed(raw.zNorm), fixed(raw.yNorm)};
                    FixedVector3 const forward{fixed(raw.xForw), fixed(raw.zForw), fixed(raw.yForw)};
                    FixedVector3 const right{FixedMultiply(normal[1], forward[2]) - FixedMultiply(normal[2], forward[1]),
                                             FixedMultiply(normal[2], forward[0]) - FixedMultiply(normal[0], forward[2]),
                                             FixedMultiply(normal[0], forward[1]) - FixedMultiply(normal[1], forward[0])};
                    for (unsigned axis = 0; axis < 3; ++axis) {
                        road.frame[axis] = right[axis] / 65536.0f;
                        road.frame[3 + axis] = normal[axis] / 65536.0f;
                        road.frame[6 + axis] = forward[axis] / 65536.0f;
                    }
                    row.polygons.push_back(road);
                }
            }
        }
        return rows;
    }
} // namespace OpenNFS::NFS3
