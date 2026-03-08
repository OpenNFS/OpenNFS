#pragma once
#include "NFS4RigidBody.h"
#include <vector>

namespace OpenNFS::NFS4 {
    struct RoadPolygon {
        std::array<Vector3,4> vertices{}; // Original High Stakes polygon order.
        Vector3 normal{0,1,0}, forward{0,0,1};
        std::uint8_t minZ{}, maxZ{255}, minX{}, maxX{255};
        std::uint8_t flags{1};
    };
    struct RoadRow {
        Vector3 position{};
        Matrix3 basis{kIdentityBasis};
        float ceilingHeight{10};
        std::uint8_t leftType{}, rightType{};
    };
    struct RoadBlock {
        Vector3 minimum{}, maximum{};
        unsigned rowCount{}; // First row is block index * 8.
        std::vector<RoadPolygon> polygons;
    };
    struct RoadScene { std::vector<RoadRow> rows; std::vector<RoadBlock> blocks; };
    struct RoadContact {
        unsigned row{}, block{};
        int polygon{-1};
        Vector3 queryPosition{}, normal{}, forward{};
        bool rowChanged{}, polygonChanged{};
        unsigned outsideSide{}; // Original fallback codes: 2 or 8.
    };
    // 0x00439fe0. Retains the cached polygon fast path, alternating block order,
    // byte-coordinate broad phase, nearest-row tie order and off-road fallback.
    [[nodiscard]] bool QueryRoad(RoadScene const &scene, Vector3 const &point, RoadContact &contact);
    struct RoadFrame { Matrix3 basis{}; Vector3 point{}; };
    [[nodiscard]] RoadFrame ContactFrame(RoadScene const &scene, RoadContact const &contact); // 0x004395f0
}
