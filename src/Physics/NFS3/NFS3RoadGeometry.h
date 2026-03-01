#pragma once

#include "NFS3RigidBody.h"
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace OpenNFS::NFS3 {
    using FixedVector3 = std::array<std::int32_t, 3>;
    struct TrackObstacle {
        Vector3 position{};
        float radius{};
        std::uint8_t type{};
        std::shared_ptr<bool> broken;
    };
    struct RoadPolygon {
        std::array<Vector3, 4> vertices{};
        Matrix3 frame{kIdentityBasis};
        std::uint8_t flags{1};
    };
    struct RoadRow {
        FixedVector3 center{};
        Matrix3 frame{kIdentityBasis};
        float leftLimit{}, rightLimit{};
        std::optional<float> ceilingHeight;
        std::shared_ptr<std::vector<TrackObstacle> const> obstacles;
        std::uint8_t wallFlags{};
        std::array<int, 2> extraNeighbours{-1, -1};
        std::vector<RoadPolygon> polygons;
    };
    struct RoadContact {
        std::size_t row{};
        int polygon{-1};
        Matrix3 frame{kIdentityBasis};
        Vector3 point{};
        unsigned surface{1};
        bool onPolygon{};
        unsigned outsideEdges{};
    };
    [[nodiscard]] FixedVector3 ToFixed(Vector3 const &point);
    [[nodiscard]] std::int32_t FixedMultiply(std::int32_t a, std::int32_t b);
    void NormalizeFixed(FixedVector3 &vector);                                       // 0x004970c0
    [[nodiscard]] Vector3 RoadEdgeNormal(RoadPolygon const &polygon, unsigned edge); // 0x00430210
    [[nodiscard]] unsigned CrossedRoadEdges(FixedVector3 const &point, RoadContact const &from, RoadContact const &to,
                                            std::span<RoadRow const> rows); // 0x0041fd60
    [[nodiscard]] std::optional<RoadContact> RoadNeighbour(RoadContact const &contact, unsigned edge,
                                                           std::span<RoadRow const> rows); // 0x0041f870
    [[nodiscard]] bool IsRoadObstacle(RoadContact const &contact, float bodyHeight, bool airborne,
                                      std::span<RoadRow const> rows); // 0x00430350
    [[nodiscard]] bool ContainsRoadPoint(FixedVector3 const &point, std::array<FixedVector3, 4> const &polygon);
    [[nodiscard]] std::size_t FindRoadRow(FixedVector3 const &point, std::span<RoadRow const> rows, std::size_t previous);
    [[nodiscard]] RoadContact QueryRoad(Vector3 const &position, std::span<RoadRow const> rows, RoadContact const &previous);
    void ConstrainRoadBounds(Vector3 &position, Matrix3 const &body, Vector3 const &halfExtents, RoadRow const &row);
    [[nodiscard]] bool HasRoadCeiling(Vector3 const &position, RoadRow const &row); // 0x00420bf0
    [[nodiscard]] float ResolveTrackObjects(Vector3 &position, MotionState &motion, Matrix3 const &basis, Vector3 const &half, float mass,
                                            float inverseMass, float inertia, bool airborne, float clearance, float speed,
                                            std::span<TrackObstacle const> objects); // 0x00430da0
    [[nodiscard]] float ResolveRoadWalls(Vector3 &position, MotionState &motion, Matrix3 const &basis, Vector3 const &half,
                                         RoadContact const &source, std::span<RoadRow const> roads, bool airborne, float mass,
                                         float inverseMass, float inertia); // 0x004304b0
} // namespace OpenNFS::NFS3
