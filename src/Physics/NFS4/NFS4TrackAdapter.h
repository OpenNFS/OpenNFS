#pragma once
#include "NFS4RoadGeometry.h"
#include "NFS4BodyCollision.h"
#include "NFS4Scenery.h"
#include <bit>
#include <NFS4/PC/CollisionData.h>
#include "NFS4Recovery.h"
#include <algorithm>

namespace OpenNFS::NFS4 {
    inline std::vector<SceneryAnimation> AnimationsFromTrack(LibOpenNFS::NFS4::CollisionData const &data,
                                                           bool animatedCollisionEnabled) {
        std::vector<SceneryAnimation> animations;
        for (auto const &source : data.animatedObjects) {
            auto &animation = animations.emplace_back();
            animation.delay = source.delay;
            animation.collidable = animatedCollisionEnabled && source.collisionCandidate;
            for (auto const &frame : source.keyframes)
                animation.frames.push_back({{frame.pt.x, frame.pt.y, frame.pt.z},
                                            {frame.od.x, frame.od.y, frame.od.z, frame.od.w}});
            // 0x00432bc0 uses the mesh extents without shifting its origin.
            auto minimum = source.vertices.at(0), maximum = minimum;
            for (auto const &vertex : source.vertices) {
                minimum = glm::min(minimum, vertex);
                maximum = glm::max(maximum, vertex);
            }
            auto const half = (maximum - minimum) * 0.5f;
            animation.half = {half.x, half.y, half.z};
        }
        return animations;
    }
    // FRD reference records retain original 16.16 positions and signed radii.
    // globalno is a shared state key: neighboring blocks can refer to one object.
    inline std::vector<std::vector<RoadsideObject>> RoadsideObjectsFromTrack(LibOpenNFS::NFS4::CollisionData const &data) {
        std::vector<std::vector<RoadsideObject>> blocks;
        blocks.reserve(data.blocks.size());
        for (auto const &source : data.blocks) {
            auto &objects = blocks.emplace_back();
            objects.reserve(source.objectReferences.size());
            for (auto const &reference : source.objectReferences) {
                objects.push_back({{reference.pt.x, reference.pt.y, reference.pt.z},
                    std::bit_cast<std::int16_t>(reference.unknown1), reference.globalno, reference.collision});
            }
        }
        return blocks;
    }
    inline RoadScene RoadsFromTrack(LibOpenNFS::NFS4::CollisionData const &data) {
        RoadScene scene;
        for (auto const &source:data.virtualRoad) {
            RoadRow row;
            row.position={source.refPt.x,source.refPt.y,source.refPt.z};
            row.ceilingHeight=data.ceilingHeights.empty() ? 10.0f : data.ceilingHeights.at(scene.rows.size());
            // FRD virtual-road offsets 0x50/0x51, consumed by original 0x004399d0.
            row.leftType=static_cast<std::uint8_t>(source.unknown2[4] & 0xff);
            row.rightType=static_cast<std::uint8_t>((source.unknown2[4] >> 8) & 0xff);
            row.leftLaneWidth=source.unknown1[0]; row.rightLaneWidth=source.unknown1[1];
            row.leftLaneCount=std::bit_cast<std::int32_t>(source.unknown2[1]);
            row.rightLaneCount=std::bit_cast<std::int32_t>(source.unknown2[2]);
            row.laneMask=source.unknown2[3];
            row.leftWall=source.leftWall; row.rightWall=source.rightWall;
            auto const recoveryOffset = [&](LibOpenNFS::NFS4::SpeedFile const &speed) {
                auto const index=scene.rows.size();
                if (!speed.recoveryOffsets.empty()) return speed.recoveryOffsets.at(index);
                // Empty profiles are useful for synthetic scenes; loaded tracks
                // have a lane byte for every row, including legacy speed files.
                if (speed.lanes.empty()) return 0.0f;
                return RoadLaneOffset(row,speed.lanes.at(index) >> 4,2.0f);
            };
            row.forwardRecoveryOffset=recoveryOffset(data.forwardSpeed);
            row.reverseRecoveryOffset=recoveryOffset(data.reverseSpeed);
            for (unsigned axis=0;axis<3;++axis) {
                row.basis[axis]=source.right[axis];
                row.basis[3+axis]=source.normal[axis];
                row.basis[6+axis]=source.forward[axis];
            }
            scene.rows.push_back(row);
        }
        for (auto const &source:data.blocks) {
            RoadBlock block;
            block.minimum={source.header.ptMin.x,source.header.ptMin.y,source.header.ptMin.z};
            block.maximum={source.header.ptMax.x,source.header.ptMax.y,source.header.ptMax.z};
            block.rowCount=source.header.nPositions;
            // The collision query uses these eight IDs, not the 300-entry
            // visibility neighborhood in nbdData.
            std::copy_n(source.header.neighbors,8,block.neighbors.begin());
            for (auto const &metadata:source.polygonRoad) {
                // 0x004327b0 points directly into FRD chunk 4 (13-byte polygons).
                // Unlike NFS3, this query consumes its vertex order unchanged.
                auto const &indices=source.polygons[4].at(metadata.vroadEntry);
                RoadPolygon polygon;
                for (unsigned v=0;v<4;++v) {
                    auto const &point=source.vertices.at(indices.vertex[v]);
                    polygon.vertices[v]={point.x,point.y,point.z};
                }
                polygon.normal={metadata.normal.x/32768.0f,metadata.normal.y/32768.0f,metadata.normal.z/32768.0f};
                polygon.forward={metadata.forward.x/32768.0f,metadata.forward.y/32768.0f,metadata.forward.z/32768.0f};
                polygon.minZ=metadata.hs_minmax[0]; polygon.maxZ=metadata.hs_minmax[1];
                polygon.minX=metadata.hs_minmax[2]; polygon.maxX=metadata.hs_minmax[3];
                polygon.flags=metadata.flags[4];
                std::copy_n(metadata.flags,4,polygon.wallEdges.begin());
                block.polygons.push_back(polygon);
            }
            scene.blocks.push_back(std::move(block));
        }
        return scene;
    }
}
