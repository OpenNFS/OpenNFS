#include "NFS3RoadGeometry.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    namespace {
        std::int32_t Wrap(std::int64_t value) {
            return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(value));
        }
        std::int32_t Subtract(std::int32_t a, std::int32_t b) {
            return Wrap(static_cast<std::int64_t>(a) - b);
        }
        Vector3 FromFixed(FixedVector3 const &v) {
            return {v[0] / 65536.0f, v[1] / 65536.0f, v[2] / 65536.0f};
        }
        bool ContainsFloat(Vector3 const &p, std::array<Vector3, 4> const &v) {
            // 0x0041e990 searches FRD float vertices. The cached fast path in
            // 0x0041f6e0 uses independently rounded 16.16 products instead.
            constexpr unsigned edges[4][2]{{1, 2}, {0, 1}, {2, 3}, {3, 0}};
            for (auto const &edge : edges) {
                auto const &a = v[edge[0]], &b = v[edge[1]];
                if ((p.z - b.z) * (a.x - b.x) > (p.x - b.x) * (a.z - b.z))
                    return false;
            }
            return true;
        }
        RoadContact Select(std::span<RoadRow const> rows, std::size_t row, int polygon) {
            RoadContact result;
            result.row = row;
            result.polygon = polygon;
            result.onPolygon = polygon >= 0;
            if (result.onPolygon) {
                auto const &p = rows[row].polygons[polygon];
                result.frame = p.frame;
                result.point = FromFixed(ToFixed(p.vertices[0]));
                result.surface = p.flags & 0x3f;
            } else {
                result.frame = rows[row].frame;
                result.point = FromFixed(rows[row].center);
            }
            return result;
        }
    } // namespace
    FixedVector3 ToFixed(Vector3 const &p) {
        auto convert = [](float f) {
            double const scaled = std::nearbyint(static_cast<double>(f * 65536.0f));
            if (!std::isfinite(scaled) || scaled < -2147483648.0 || scaled > 2147483647.0)
                throw std::out_of_range("NFS3 track coordinate outside 16.16 range");
            return static_cast<std::int32_t>(scaled);
        };
        return {convert(p.x), convert(p.y), convert(p.z)};
    }
    std::int32_t FixedMultiply(std::int32_t a, std::int32_t b) {
        auto const product = static_cast<std::int64_t>(a) * b;
        return Wrap((product >> 16) + ((static_cast<std::uint64_t>(product) >> 15) & 1));
    }
    void NormalizeFixed(FixedVector3 &vector) {
        constexpr std::array<std::uint32_t, 32> kSqrtSlope{6949350, 4913933, 3474675, 2456966, 1737338, 1228483, 868669, 614242,
                                                           434334,  307121,  217167,  153560,  108584,  76780,   54292,  38390,
                                                           27146,   19195,   13573,   9598,    6786,    4799,    3393,   2399,
                                                           1697,    1200,    848,     600,     424,     300,     212,    150};
        constexpr std::array<std::uint32_t, 32> kSqrtIntercept{152,    215,    304,     430,     608,     860,     1217,    1721,
                                                               2433,   3441,   4867,    6883,    9734,    13765,   19467,   27531,
                                                               38934,  55061,  77868,   110122,  155736,  220244,  311472,  440488,
                                                               622945, 880977, 1245890, 1761954, 2491779, 3523908, 4983558, 7047816};
        auto v = vector;
        auto shrink = [&] {
            for (auto &component : v)
                component >>= 1;
        };
        while (std::any_of(v.begin(), v.end(), [](auto component) { return std::abs(static_cast<std::int64_t>(component)) > 0x1000000; }))
            shrink();
        std::array<std::uint32_t, 3> squares;
        for (;;) {
            for (unsigned i = 0; i < 3; ++i)
                squares[i] = static_cast<std::uint32_t>(FixedMultiply(v[i], v[i]));
            if ((squares[0] >> 2) + (squares[1] >> 2) + (squares[2] >> 2) <= 0x40000000)
                break;
            shrink();
        }
        std::uint32_t const squared = squares[0] + squares[1] + squares[2];
        if (!squared)
            return;
        unsigned const exponent = 31 - std::countl_zero(squared);
        auto const length =
            static_cast<std::uint32_t>((static_cast<std::uint64_t>(squared) * kSqrtSlope[exponent]) >> 16) + kSqrtIntercept[exponent];
        if (length)
            for (unsigned i = 0; i < 3; ++i)
                vector[i] = Wrap((static_cast<std::int64_t>(v[i]) * 65536) / length);
    }
    Vector3 RoadEdgeNormal(RoadPolygon const &polygon, unsigned edge) {
        unsigned a = 0, b = 0;
        switch (edge) {
        case 1:
            a = 2;
            b = 1;
            break;
        case 2:
            a = 0;
            b = 3;
            break;
        case 4:
            a = 1;
            b = 0;
            break;
        case 8:
            a = 3;
            b = 2;
            break;
        default:
            throw std::invalid_argument("Invalid road edge");
        }
        auto const first = ToFixed(polygon.vertices[a]), second = ToFixed(polygon.vertices[b]);
        FixedVector3 direction{Subtract(first[0], second[0]), 0, Subtract(first[2], second[2])};
        NormalizeFixed(direction);
        return {-direction[2] / 65536.0f, 0, direction[0] / 65536.0f};
    }
    bool IsRoadObstacle(RoadContact const &contact, float bodyHeight, bool airborne, std::span<RoadRow const> rows) {
        if (!contact.onPolygon || contact.outsideEdges || contact.surface == 0 || contact.surface == 14)
            return true;
        auto const &polygon = rows[contact.row].polygons[contact.polygon];
        float lowest = INFINITY;
        for (auto const &vertex : polygon.vertices)
            lowest = std::min(lowest, ToFixed(vertex)[1] / 65536.0f);
        return bodyHeight < static_cast<float>(static_cast<double>(lowest) + (airborne ? -2.0 : -0.6));
    }
    unsigned CrossedRoadEdges(FixedVector3 const &point, RoadContact const &from, RoadContact const &to, std::span<RoadRow const> rows) {
        unsigned mask = from.outsideEdges | to.outsideEdges;
        if (from.row == to.row && from.polygon == to.polygon)
            return mask;
        if (!from.onPolygon)
            return mask;
        auto const &polygon = rows[from.row].polygons[from.polygon];
        constexpr unsigned edges[4][2]{{1, 2}, {3, 0}, {0, 1}, {2, 3}};
        for (unsigned i = 0; i < 4; ++i) {
            auto const a = ToFixed(polygon.vertices[edges[i][0]]), b = ToFixed(polygon.vertices[edges[i][1]]);
            auto const cross = Subtract(FixedMultiply(Subtract(a[0], b[0]), Subtract(point[2], b[2])),
                                        FixedMultiply(Subtract(point[0], b[0]), Subtract(a[2], b[2])));
            if (cross > (i < 2 ? -0x18001 : -1))
                mask |= 1u << i;
        }
        return mask;
    }
    std::optional<RoadContact> RoadNeighbour(RoadContact const &contact, unsigned edge, std::span<RoadRow const> rows) {
        if (!contact.onPolygon)
            return std::nullopt;
        auto select = [&](std::size_t row, int index) -> std::optional<RoadContact> {
            if (index < 0 || index >= static_cast<int>(rows[row].polygons.size()))
                return std::nullopt;
            auto const &p = rows[row].polygons[index];
            if ((p.flags & 0xf) == 0xe || p.frame[4] == 0)
                return std::nullopt;
            return Select(rows, row, index);
        };
        if (edge == 1 || edge == 2)
            return select(contact.row, contact.polygon + (edge == 1 ? -1 : 1));
        if (edge != 4 && edge != 8)
            throw std::invalid_argument("Invalid road neighbour edge");
        auto const row = (contact.row + rows.size() + (edge == 4 ? 1 : -1)) % rows.size();
        auto const &source = rows[contact.row].polygons[contact.polygon];
        for (std::size_t i = 0; i < rows[row].polygons.size(); ++i) {
            auto const &candidate = rows[row].polygons[i];
            if ((candidate.flags & 0xf) == 0xe)
                continue;
            unsigned matches = 0;
            for (auto const &a : source.vertices)
                for (auto const &b : candidate.vertices)
                    if (std::abs(a.x - b.x) < 0.2 && std::abs(a.y - b.y) < 0.2 && std::abs(a.z - b.z) < 0.2)
                        ++matches;
            if (matches > 1)
                return select(row, static_cast<int>(i));
        }
        return std::nullopt;
    }
    bool ContainsRoadPoint(FixedVector3 const &p, std::array<FixedVector3, 4> const &v) {
        constexpr unsigned edges[4][2]{{1, 2}, {0, 1}, {2, 3}, {3, 0}};
        for (auto const &edge : edges) {
            auto const &a = v[edge[0]], &b = v[edge[1]];
            if (FixedMultiply(Subtract(a[0], b[0]), Subtract(p[2], b[2])) > FixedMultiply(Subtract(p[0], b[0]), Subtract(a[2], b[2])))
                return false;
        }
        return true;
    }
    std::size_t FindRoadRow(FixedVector3 const &p, std::span<RoadRow const> rows, std::size_t previous) {
        if (rows.empty())
            throw std::invalid_argument("NFS3 track has no virtual road");
        auto distance = [&](std::size_t i) {
            auto const x = Subtract(p[0], rows[i].center[0]) >> 9;
            auto const z = Subtract(p[2], rows[i].center[2]) >> 9;
            return Wrap(static_cast<std::int64_t>(x) * x + static_cast<std::int64_t>(z) * z);
        };
        auto row = previous % rows.size();
        for (std::size_t visited = 0; visited < rows.size(); ++visited) {
            auto const d = distance(row);
            auto const next = (row + 1) % rows.size();
            if (distance(next) < d) {
                row = next;
                continue;
            }
            auto const before = (row + rows.size() - 1) % rows.size();
            if (distance(before) < d) {
                row = before;
                continue;
            }
            return row;
        }
        throw std::runtime_error("NFS3 virtual road search did not converge");
    }
    RoadContact QueryRoad(Vector3 const &position, std::span<RoadRow const> rows, RoadContact const &previous) {
        auto const fixed = ToFixed(position);
        if (previous.onPolygon && previous.outsideEdges == 0 && previous.row < rows.size() && previous.polygon >= 0 &&
            static_cast<std::size_t>(previous.polygon) < rows[previous.row].polygons.size()) {
            auto const &poly = rows[previous.row].polygons[previous.polygon];
            std::array<FixedVector3, 4> vertices;
            for (unsigned i = 0; i < 4; ++i)
                vertices[i] = ToFixed(poly.vertices[i]);
            if (ContainsRoadPoint(fixed, vertices))
                return previous;
        }
        auto const nearest = FindRoadRow(fixed, rows, previous.row);
        auto row = nearest;
        auto const point = FromFixed(fixed);
        unsigned outsideEdges = 0;
        auto primarySearch = [&](std::size_t seed, int previousPolygon) -> std::optional<RoadContact> {
            row = seed;
            int const count = static_cast<int>(rows[row].polygons.size());
            int const start = previousPolygon >= 0 && previousPolygon < count - 1 && outsideEdges == 0 ? previousPolygon : (count - 1) / 2;
            outsideEdges = 0;
            for (int attempt = 0; attempt <= 10; ++attempt) {
                auto const &polygons = rows[row].polygons;
                auto matches = [&](int i) { return (polygons[i].flags & 0xf) != 0xe && ContainsFloat(point, polygons[i].vertices); };
                auto edgeInside = [&](int i, unsigned a, unsigned b) {
                    auto const &v = polygons[i].vertices;
                    return (point.z - v[b].z) * (v[a].x - v[b].x) <= (point.x - v[b].x) * (v[a].z - v[b].z);
                };
                auto distance = [&](int i, unsigned a, unsigned b) {
                    auto const &v = polygons[i].vertices;
                    float const first = std::abs(point.x - v[a].x) + std::abs(point.z - v[a].z);
                    return std::nearbyint((std::abs(point.x - v[b].x) + std::abs(point.z - v[b].z)) + first);
                };
                float best = 2147483647.0f;
                for (int i = std::max(0, std::min(start, static_cast<int>(polygons.size()) - 2)); i < static_cast<int>(polygons.size());
                     ++i) {
                    if (matches(i))
                        return Select(rows, row, i);
                    if (i == static_cast<int>(polygons.size()) - 1) {
                        if (!outsideEdges && edgeInside(i, 1, 2))
                            outsideEdges = 2;
                        break;
                    }
                    float const candidate = distance(i, 0, 2);
                    if (best < candidate && (polygons[i].flags & 0xf) != 0xe)
                        break;
                    best = candidate;
                }
                best = 2147483647.0f;
                for (int i = std::min(start - 1, static_cast<int>(polygons.size()) - 1); i >= 0; --i) {
                    if (matches(i))
                        return Select(rows, row, i);
                    if (i == 0) {
                        if (!outsideEdges && edgeInside(i, 3, 0))
                            outsideEdges = 1;
                        break;
                    }
                    float const candidate = distance(i, 1, 3);
                    if (best < candidate && (polygons[i].flags & 0xf) != 0xe)
                        break;
                    best = candidate;
                }
                int const offset = attempt % 2 == 0 ? attempt + 1 : -attempt - 1;
                auto const next = static_cast<std::int64_t>(row) + offset;
                row = static_cast<std::size_t>((next % static_cast<std::int64_t>(rows.size()) + rows.size()) % rows.size());
            }
            row = seed;
            return std::nullopt;
        };
        if (auto hit = primarySearch(nearest, previous.polygon))
            return *hit;
        auto squaredDistance = [&](std::size_t i) {
            auto const x = Subtract(fixed[0], rows[i].center[0]) >> 12;
            auto const z = Subtract(fixed[2], rows[i].center[2]) >> 12;
            return Wrap((static_cast<std::int64_t>(x) * x >> 6) + (static_cast<std::int64_t>(z) * z >> 6));
        };
        // 0x0041f330: try the closer extra neighbour of the old row,
        // old row + 1, then old row - 1; restore the query after each miss.
        for (int offset : {0, 1, -1}) {
            row = (previous.row + rows.size() + offset) % rows.size();
            auto const neighbours = rows[row].extraNeighbours;
            auto distance = [&](int index) -> std::uint32_t {
                return index < 0 || static_cast<std::size_t>(index) >= rows.size() ? UINT32_MAX
                                                                                   : static_cast<std::uint32_t>(squaredDistance(index));
            };
            int const neighbour = distance(neighbours[0]) < distance(neighbours[1]) ? neighbours[0] : neighbours[1];
            if (neighbour < 0 || static_cast<std::size_t>(neighbour) >= rows.size())
                continue;
            auto const savedRow = row;
            auto const savedEdges = outsideEdges;
            if (auto hit = primarySearch(FindRoadRow(fixed, rows, neighbour), -1))
                return *hit;
            row = savedRow;
            outsideEdges = savedEdges;
        }
        if (squaredDistance(row) > 0x10000) {
            std::size_t seed = 0;
            for (std::size_t i = 8; i < rows.size(); i += 8)
                if (squaredDistance(i) < squaredDistance(seed))
                    seed = i;
            row = FindRoadRow(fixed, rows, seed);
            outsideEdges = 0;
            if (auto hit = primarySearch(row, -1))
                return *hit;
            // Edge fallback precedes the global retry in 0x0041f500.
            // A failed retry goes directly to the rescue-point search.
            outsideEdges = 0;
        }
        auto const &polygons = rows[row].polygons;
        if (!polygons.empty() && outsideEdges) {
            auto result = Select(rows, row, outsideEdges == 2 ? static_cast<int>(polygons.size()) - 1 : 0);
            result.outsideEdges = outsideEdges;
            result.frame = rows[row].frame;
            result.point = FromFixed(rows[row].center);
            return result;
        }
        FixedVector3 rescue = fixed;
        rescue[0] = Wrap(static_cast<std::int64_t>(fixed[0]) + (Subtract(rows[row].center[0], fixed[0]) >> 5));
        rescue[2] = Wrap(static_cast<std::int64_t>(fixed[2]) + (Subtract(rows[row].center[2], fixed[2]) >> 5));
        auto const rescuePoint = FromFixed(rescue);
        auto candidateRow = row;
        for (int attempt = 0; attempt < 7; ++attempt) {
            auto const &candidates = rows[candidateRow].polygons;
            for (std::size_t i = 0; i < candidates.size(); ++i)
                if ((candidates[i].flags & 0xf) != 0xe && ContainsFloat(rescuePoint, candidates[i].vertices))
                    return Select(rows, candidateRow, static_cast<int>(i));
            int const offset = attempt % 2 == 0 ? attempt + 1 : -attempt - 1;
            auto const next = static_cast<std::int64_t>(candidateRow) + offset;
            candidateRow = static_cast<std::size_t>((next % static_cast<std::int64_t>(rows.size()) + rows.size()) % rows.size());
        }
        return Select(rows, row, -1);
    }
    void ConstrainRoadBounds(Vector3 &position, Matrix3 const &body, Vector3 const &half, RoadRow const &row) {
        Vector3 const center = FromFixed(row.center);
        Vector3 const right{row.frame[0], row.frame[1], row.frame[2]};
        float correction = 0;
        for (unsigned i = 0; i < 8; ++i) {
            unsigned const corner = i % 4;
            auto const offset =
                Transform({corner == 1 || corner == 2 ? half.x : -half.x, i < 4 ? half.y : -half.y, corner < 2 ? half.z : -half.z}, body);
            float const distance =
                Dot({(position.x + offset.x) - center.x, (position.y + offset.y) - center.y, (position.z + offset.z) - center.z}, right);
            float candidate = 0;
            if (distance > row.rightLimit && (row.wallFlags & 0xf))
                candidate = row.rightLimit - distance;
            if (distance < -row.leftLimit && (row.wallFlags & 0xf0))
                candidate = -row.leftLimit - distance;
            if (std::abs(candidate) > std::abs(correction))
                correction = candidate;
        }
        position.x += right.x * correction;
        position.y += right.y * correction;
        position.z += right.z * correction;
    }
    bool HasRoadCeiling(Vector3 const &position, RoadRow const &row) {
        auto const center = FromFixed(row.center);
        float const side =
            Dot({position.x - center.x, position.y - center.y, position.z - center.z}, {row.frame[0], row.frame[1], row.frame[2]});
        unsigned const right = row.wallFlags & 15, left = row.wallFlags >> 4;
        unsigned const type = side > 0 ? (right ? right : left) : (left ? left : right);
        return type == 2;
    }
    float ResolveTrackObjects(Vector3 &position, MotionState &motion, Matrix3 const &basis, Vector3 const &half, float mass,
                              float inverseMass, float inertia, bool airborne, float clearance, float speed,
                              std::span<TrackObstacle const> objects) {
        float impact = 0;
        for (auto const &object : objects) {
            float const x = std::abs(object.position.x - position.x), z = std::abs(object.position.z - position.z);
            float const distance = std::max(x, z) + std::min(x, z) * 0.25f;
            if (!(distance < object.radius + inertia && clearance < object.radius * 2))
                continue;
            Vector3 const delta{object.position.x - position.x, 0, object.position.z - position.z};
            if (std::abs(Dot(delta, {basis[0], basis[1], basis[2]})) > half.x + object.radius ||
                std::abs(Dot(delta, {basis[6], basis[7], basis[8]})) > half.z + object.radius)
                continue;
            if (object.type == 2) {
                if (object.broken && *object.broken)
                    continue;
                if (std::nearbyint(std::abs(motion.velocity.x) + std::abs(motion.velocity.z)) >= 11) {
                    if (object.broken)
                        *object.broken = true;
                    impact = 15;
                    continue;
                }
            }
            if (object.type == 3) {
                if (speed > 2)
                    impact = 15;
                continue;
            }
            Vector3 normal{position.x - object.position.x, 0, position.z - object.position.z};
            (void)Normalize(normal);
            Vector3 const point{normal.x * object.radius + object.position.x, normal.y * object.radius + object.position.y,
                                normal.z * object.radius + object.position.z};
            float const response = ResolveBodyPlane(position, motion, basis, half, point, normal, mass, inverseMass, inertia, airborne, 0);
            if (response != 0)
                impact = response;
            if (impact != 0)
                impact *= 0.5f;
        }
        return impact;
    }
    float ResolveRoadWalls(Vector3 &position, MotionState &motion, Matrix3 const &basis, Vector3 const &half, RoadContact const &source,
                           std::span<RoadRow const> roads, bool airborne, float mass, float inverseMass, float inertia) {
        if (!source.onPolygon)
            return 0;
        Vector3 const advance{motion.velocity.x * (1.0f / 32.0f), motion.velocity.y * (1.0f / 32.0f), motion.velocity.z * (1.0f / 32.0f)};
        float accumulated = 0;
        auto const increment = RotationIncrement({motion.angularVelocity.x * (1.0f / 32.0f), motion.angularVelocity.y * (1.0f / 32.0f),
                                                  motion.angularVelocity.z * (1.0f / 32.0f)},
                                                 accumulated);
        auto const predicted = Multiply(increment, basis);
        float const y = airborne ? half.y : 0;
        std::array<Vector3, 8> const corners{{{-half.x, y, half.z},
                                              {half.x, y, half.z},
                                              {half.x, y, -half.z},
                                              {-half.x, y, -half.z},
                                              {-half.x, -half.y, half.z},
                                              {half.x, -half.y, half.z},
                                              {half.x, -half.y, -half.z},
                                              {-half.x, -half.y, -half.z}}};
        auto const &polygon = (roads)[source.row].polygons[source.polygon];
        Vector3 const initialPosition = position;
        for (unsigned i = 0; i < (airborne ? 8u : 4u); ++i) {
            auto const offset = Transform(corners[i], predicted);
            Vector3 const corner{initialPosition.x + offset.x, initialPosition.y + offset.y, initialPosition.z + offset.z};
            Vector3 const target{corner.x + advance.x, corner.y + advance.y, corner.z + advance.z};
            auto const contact = QueryRoad(target, roads, source);
            if (!IsRoadObstacle(contact, position.y, airborne != 0, roads))
                continue;
            unsigned const crossed = CrossedRoadEdges(ToFixed(target), source, contact, roads);
            if (!crossed)
                continue;
            unsigned blocked = 0;
            Vector3 normal{};
            float count = 0;
            for (unsigned edge = 1; edge <= 8; edge <<= 1) {
                if (!(crossed & edge))
                    continue;
                auto const neighbour = RoadNeighbour(source, edge, roads);
                if (neighbour && !IsRoadObstacle(*neighbour, position.y, airborne != 0, roads))
                    continue;
                auto const n = RoadEdgeNormal(polygon, edge);
                normal.x += n.x;
                normal.y += n.y;
                normal.z += n.z;
                count += 1;
                blocked |= edge;
            }
            if (count == 0) {
                normal = {position.x - target.x, position.y - target.y, position.z - target.z};
                blocked = crossed;
            } else {
                normal.x *= 1.0f / count;
                normal.z *= 1.0f / count;
                normal.y = 0;
            }
            if (Normalize(normal) == 0)
                return 0;
            unsigned vertex;
            if (blocked & 4)
                vertex = blocked & 1 ? 1 : 0;
            else if (blocked & 8)
                vertex = blocked & 1 ? 2 : 3;
            else
                vertex = blocked & 1 ? 1 : 0;
            auto const fixed = ToFixed(polygon.vertices[vertex]);
            Vector3 const point{fixed[0] / 65536.0f, fixed[1] / 65536.0f, fixed[2] / 65536.0f};
            float const impact = ResolvePointContact(position, motion, basis, corner, point, normal, mass, inverseMass, inertia);
            if (impact != 0)
                return impact;
        }
        return 0;
    }
} // namespace OpenNFS::NFS3
