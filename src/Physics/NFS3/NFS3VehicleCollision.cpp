#include "NFS3VehicleCollision.h"
#include <algorithm>
#include <cmath>

namespace OpenNFS::NFS3 {
    namespace {
        constexpr float kSeparationDistance = 0.25f;
        constexpr float kImpactAirborneThreshold = 5.0f;
        constexpr float kCollisionRadiansPerTurn = 6.28318452835083f;
        Vector3 Axis(Matrix3 const &m, unsigned i) {
            return {m[i * 3], m[i * 3 + 1], m[i * 3 + 2]};
        }
        Vector3 Subtract(Vector3 const &a, Vector3 const &b) {
            return {a.x - b.x, a.y - b.y, a.z - b.z};
        }
        Vector3 Scale(Vector3 const &v, float s) {
            return {v.x * s, v.y * s, v.z * s};
        }
        void Add(Vector3 &a, Vector3 const &b) {
            a.x += b.x;
            a.y += b.y;
            a.z += b.z;
        }
        struct Contact {
            Vector3 point{};
            int kind{};
        };
        bool Inside(Vector3 const &p, Vector3 const &h) {
            return p.z <= h.z && -h.z <= p.z && p.x <= h.x && -h.x <= p.x && p.y <= h.y && -h.y <= p.y;
        }
        Contact FindContact(CollisionVehicle const &a, CollisionVehicle const &b, Matrix3 const &relative) {
            auto const delta = Subtract(b.position, a.position);
            auto const inA = InverseTransform(delta, a.basis), inB = InverseTransform(delta, b.basis);
            constexpr std::array<Vector3, 6> faces{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {-1, 0, 0}, {0, -1, 0}, {0, 0, -1}}};
            constexpr std::array<Vector3, 8> corners{
                {{1, 1, 1}, {1, 1, -1}, {1, -1, 1}, {1, -1, -1}, {-1, 1, 1}, {-1, 1, -1}, {-1, -1, 1}, {-1, -1, -1}}};
            for (int kind = 1; kind <= 4; ++kind) {
                bool const swapped = kind == 2 || kind == 4;
                auto const &source = swapped ? a : b;
                auto const &target = swapped ? b : a;
                auto const &h = source.halfExtents;
                unsigned const count = kind <= 2 ? 6 : 8;
                for (unsigned i = 0; i < count; ++i) {
                    auto const sign = kind <= 2 ? faces[i] : corners[i];
                    Vector3 local;
                    if (!swapped) {
                        local.x = ((inA.x + sign.z * (relative[6] * h.z)) + sign.x * (relative[0] * h.x)) + sign.y * (relative[3] * h.y);
                        local.y = ((inA.y + sign.z * (relative[7] * h.z)) + sign.y * (relative[4] * h.y)) + sign.x * (relative[1] * h.x);
                        local.z = ((inA.z + sign.z * (relative[8] * h.z)) + sign.y * (relative[5] * h.y)) + sign.x * (relative[2] * h.x);
                    } else {
                        local.x = ((sign.z * (relative[2] * h.z) + sign.x * (relative[0] * h.x)) + sign.y * (relative[1] * h.y)) - inB.x;
                        local.y = ((sign.z * (relative[5] * h.z) + sign.y * (relative[4] * h.y)) + sign.x * (relative[3] * h.x)) - inB.y;
                        local.z = ((sign.z * (relative[8] * h.z) + sign.y * (relative[7] * h.y)) + sign.x * (relative[6] * h.x)) - inB.z;
                    }
                    if (!Inside(local, target.halfExtents))
                        continue;
                    auto const &m = source.basis;
                    Contact result;
                    result.kind = kind;
                    result.point = {((m[0] * h.x * sign.x + source.position.x) + m[3] * h.y * sign.y) + m[6] * h.z * sign.z,
                                    ((m[1] * h.x * sign.x + source.position.y) + m[4] * h.y * sign.y) + m[7] * h.z * sign.z,
                                    ((m[2] * h.x * sign.x + source.position.z) + m[5] * h.y * sign.y) + m[8] * h.z * sign.z};
                    // The original also writes a contact normal here. Neither
                    // centre separation nor pair response consumes that normal.
                    return result;
                }
            }
            return {};
        }
        void Respond(CollisionVehicle &a, CollisionVehicle &b, Vector3 const &point) {
            auto const leverA = Subtract(point, a.position), leverB = Subtract(point, b.position);
            auto velocityA = Cross(Scale(a.motion.angularVelocity, kCollisionRadiansPerTurn), leverA);
            auto velocityB = Cross(Scale(b.motion.angularVelocity, kCollisionRadiansPerTurn), leverB);
            Add(velocityA, a.motion.velocity);
            Add(velocityB, b.motion.velocity);
            auto const impulseA = Scale(Subtract(velocityB, velocityA), b.mass);
            auto const impulseB = Scale(Subtract(velocityA, velocityB), a.mass);
            float const inverseTotal = 1.0f / (a.mass + b.mass);
            auto const delta = Subtract(b.position, a.position);
            if (Dot(delta, impulseA) < 0) {
                a.impact =
                    ApplyCollisionImpulse(a.motion, impulseA, leverA, a.mass, a.inverseMass, a.rotationInertia, inverseTotal * a.mass);
                if (a.impact > kImpactAirborneThreshold)
                    ++a.airborne;
            }
            if (Dot(delta, impulseB) > 0) {
                b.impact =
                    ApplyCollisionImpulse(b.motion, impulseB, leverB, b.mass, b.inverseMass, b.rotationInertia, inverseTotal * b.mass);
                if (b.impact > kImpactAirborneThreshold)
                    ++b.airborne;
            }
        }
    } // namespace
    void ResolveVehicleCollision(CollisionVehicle &a, CollisionVehicle &b) {
        Matrix3 relative;
        for (unsigned j = 0; j < 3; ++j)
            for (unsigned i = 0; i < 3; ++i)
                relative[j * 3 + i] = Dot(Axis(a.basis, i), Axis(b.basis, j));
        bool collided = false;
        Vector3 point{};
        for (unsigned pass = 0; pass < 33; ++pass) {
            bool separated = false;
            for (unsigned step = 0; step < 4; ++step) {
                auto contact = FindContact(a, b, relative);
                if (!contact.kind)
                    break;
                point = contact.point;
                // 0x0042fe10 receives the centre delta, not the contact normal
                // computed by the preceding face/corner classifier.
                auto direction = Subtract(b.position, a.position);
                (void)Normalize(direction);
                float const inverseTotal = 1.0f / (a.mass + b.mass);
                Add(a.position, Scale(direction, -((b.mass * inverseTotal) * kSeparationDistance)));
                Add(b.position, Scale(direction, (a.mass * inverseTotal) * kSeparationDistance));
                separated = true;
            }
            if (!separated)
                break;
            collided = true;
        }
        if (collided)
            Respond(a, b, point);
    }
} // namespace OpenNFS::NFS3
