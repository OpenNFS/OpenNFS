#pragma once
#include "NFS4RoadGeometry.h"
#include <NFS4/PC/CollisionData.h>
#include <algorithm>

namespace OpenNFS::NFS4 {
    inline RoadScene RoadsFromTrack(LibOpenNFS::NFS4::CollisionData const &data) {
        RoadScene scene;
        for (auto const &source:data.virtualRoad) {
            RoadRow row;
            row.position={source.refPt.x,source.refPt.y,source.refPt.z};
            row.ceilingHeight=data.ceilingHeights.empty() ? 10.0f : data.ceilingHeights.at(scene.rows.size());
            // FRD virtual-road offsets 0x50/0x51, consumed by original 0x004399d0.
            row.leftType=static_cast<std::uint8_t>(source.unknown2[4] & 0xff);
            row.rightType=static_cast<std::uint8_t>((source.unknown2[4] >> 8) & 0xff);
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
