#include "NFS4RigidBody.h"
#include "../Shared/OriginalFloat.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    float Dot(Vector3 const &a, Vector3 const &b) {
        return (a.x * b.x + a.y * b.y) + a.z * b.z;
    }
    Vector3 Transform(Vector3 const &v, Matrix3 const &m) {
        return {(v.x * m[0] + v.y * m[3]) + v.z * m[6],
                (v.x * m[1] + v.y * m[4]) + v.z * m[7],
                (v.x * m[2] + v.y * m[5]) + v.z * m[8]};
    }
    namespace {
        constexpr float kMinimumRotationTurns = std::bit_cast<float>(0x37fba882u);
        constexpr float kNormalizationTurns = 0.03125f;
        constexpr double kRadiansPerTurn = 6.283184714;
        constexpr float kMaximumAirborneRotation = 2.4f;

        Vector3 Scale(Vector3 const &v, float s) { return {v.x * s, v.y * s, v.z * s}; }
        void Add(Vector3 &v, Vector3 const &a) { v.x += a.x; v.y += a.y; v.z += a.z; }
        float Length(Vector3 const &v) { return std::sqrt(Dot(v, v)); }
        Vector3 Cross(Vector3 const &a, Vector3 const &b) {
            return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
        }
        Vector3 Subtract(Vector3 const &a, Vector3 const &b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
        float CollisionEnergy(Vector3 const &velocity, Vector3 const &angular, float mass, Vector3 const &inertia) {
            float const linearSpeed = Length(velocity), angularSpeed = Length(angular);
            float const linear = ((.5f * linearSpeed) * linearSpeed) * mass;
            float const angularSquared = (.5f * angularSpeed) * angularSpeed;
            return Length(inertia) * angularSquared + linear;
        }
        void DampCollisionMotion(Vector3 &velocity, Vector3 &angular, Matrix3 const &basis, Vector3 const &normal) {
            constexpr float kFriction = .958f, kSpeedThreshold = 22.0f;
            auto local = RoadNormalInBody(basis, velocity);
            auto localAngular = RoadNormalInBody(basis, angular);
            auto const localNormal = RoadNormalInBody(basis, normal);
            auto const projection = Scale(localNormal, Dot(local, localNormal));
            auto tangent = Subtract(local, projection);
            if (std::abs(tangent.x) > kSpeedThreshold) tangent.x *= kFriction;
            if (std::abs(tangent.y) > kSpeedThreshold) tangent.y *= kFriction;
            if (std::abs(tangent.z) > kSpeedThreshold) {
                float const alignment = Dot({basis[3],basis[4],basis[5]}, normal);
                tangent.z = alignment > .9 ? ClassicPhysics::MultiplyOriginalConstant(tangent.z, .975) : tangent.z * kFriction;
            }
            Add(tangent, projection);
            auto const angularProjection = Scale(localNormal, Dot(localAngular, localNormal));
            localAngular = Subtract(localAngular, angularProjection);
            Add(localAngular, Scale(angularProjection, kFriction));
            velocity = Transform(tangent, basis);
            angular = Transform(localAngular, basis);
        }
        // 0x0054b9e0: left/right describe mathematical multiplication,
        // whereas the original Watcom EAX/EDX arguments are right/left.
        Matrix3 Multiply(Matrix3 const &left, Matrix3 const &right) {
            Matrix3 result{};
            for (unsigned c = 0; c < 3; ++c)
                for (unsigned r = 0; r < 3; ++r)
                    result[c * 3 + r] = (right[c * 3] * left[r] + right[c * 3 + 1] * left[3 + r])
                                        + right[c * 3 + 2] * left[6 + r];
            return result;
        }
        void NormalizeBasis(Matrix3 &basis) {
            constexpr std::array<float, 10> coefficients{1, -.5f, .375f, -.3125f, .2734375f,
                -.24609375f, .2255859375f, -.20947265625f, .196380615234375f, -.1854705810546875f};
            Matrix3 const transpose{basis[0], basis[3], basis[6], basis[1], basis[4], basis[7], basis[2], basis[5], basis[8]};
            Matrix3 error = Multiply(basis, transpose);
            for (unsigned i = 0; i < 9; ++i) error[i] -= kIdentityBasis[i];
            Matrix3 power = kIdentityBasis, correction = kIdentityBasis;
            for (unsigned term = 1; term < coefficients.size(); ++term) {
                power = Multiply(error, power);
                for (unsigned i = 0; i < 9; ++i) correction[i] += power[i] * coefficients[term];
            }
            basis = Multiply(correction, basis);
        }
        std::array<float, 2> SinCos(float turns) {
            float const radians = ClassicPhysics::MultiplyOriginalConstant(turns, kRadiansPerTurn);
            return {static_cast<float>(std::sin(static_cast<double>(radians))),
                    static_cast<float>(std::cos(static_cast<double>(radians)))};
        }
    }
    void IntegratePosition(Vector3 &position, Vector3 const &velocity) {
        position.x += velocity.x * kPositionStepSeconds;
        position.y += velocity.y * kPositionStepSeconds;
        position.z += velocity.z * kPositionStepSeconds;
    }
    void RotateBasis(Matrix3 &basis,Vector3 const &turns) {
        float const amount=(std::abs(turns.x)+std::abs(turns.y))+std::abs(turns.z);
        if (amount<kMinimumRotationTurns) return;
        auto const y = SinCos(turns.y);
        Matrix3 increment{y[1], 0, -y[0], 0, 1, 0, y[0], 0, y[1]};
        if (std::abs(turns.x) > kMinimumRotationTurns) {
            auto const x = SinCos(turns.x);
            increment = Multiply(increment, {1, 0, 0, 0, x[1], x[0], 0, -x[0], x[1]});
        }
        if (std::abs(turns.z) > kMinimumRotationTurns) {
            auto const z = SinCos(turns.z);
            increment = Multiply({z[1], z[0], 0, -z[0], z[1], 0, 0, 0, 1}, increment);
        }
        basis = Multiply(increment, basis);
    }
    void IntegrateOrientation(Matrix3 &basis, Vector3 const &angularVelocity,
                              float &accumulatedTurns, std::uint8_t &normalizationTicks, unsigned frequency) {
        if (frequency != 32 && frequency != 64) throw std::invalid_argument("High Stakes orientation frequency must be 32 or 64 Hz");
        float const step = frequency == 64 ? 1.0f / 64 : 1.0f / 32;
        Vector3 const turns{angularVelocity.x * step, angularVelocity.y * step, angularVelocity.z * step};
        float const amount = (std::abs(turns.x) + std::abs(turns.y)) + std::abs(turns.z);
        if (amount < kMinimumRotationTurns) return;
        accumulatedTurns += amount;
        RotateBasis(basis,turns);
        bool normalize = accumulatedTurns > kNormalizationTurns;
        if (!normalize) normalize = --normalizationTicks == 0;
        if (normalize) {
            NormalizeBasis(basis);
            accumulatedTurns = 0;
            normalizationTicks = static_cast<std::uint8_t>(frequency);
        }
    }
    Vector3 RoadNormalInBody(Matrix3 const &basis, Vector3 const &normal) {
        return {Dot({basis[0], basis[1], basis[2]}, normal), Dot({basis[3], basis[4], basis[5]}, normal),
                Dot({basis[6], basis[7], basis[8]}, normal)};
    }
    float BoxPlaneClearance(Vector3 const &position, Matrix3 const &basis, Vector3 const &half,
                             Vector3 const &point, Vector3 const &normal) {
        auto const projection = RoadNormalInBody(basis, normal);
        float const x = projection.x * half.x, y = projection.y * half.y, z = projection.z * half.z;
        float const sx = x >= 0 ? -x : x, sy = y >= 0 ? -y : y, sz = z >= 0 ? -z : z;
        return ((sy + sx) + sz) + Dot(normal, {position.x - point.x, position.y - point.y, position.z - point.z});
    }
    void LimitAirborneRotation(Vector3 &velocity) {
        velocity.x = std::clamp(velocity.x, -kMaximumAirborneRotation, kMaximumAirborneRotation);
        velocity.y = std::clamp(velocity.y, -kMaximumAirborneRotation, kMaximumAirborneRotation);
        velocity.z = std::clamp(velocity.z, -kMaximumAirborneRotation, kMaximumAirborneRotation);
    }
    float BodyCollisionEnergy(Vector3 const &velocity, Vector3 const &angular, float mass, Vector3 const &inertia) {
        return CollisionEnergy(velocity,angular,mass,inertia);
    }
    float ApplyCollisionImpulse(Vector3 &velocity, Vector3 &angularVelocity,
        Matrix3 const &basis, Vector3 impulse, Vector3 lever, float mass, float inverseMass,
        Vector3 const &inertia, float responseScale, float strongImpactScale) {
        if (mass <= 0 || inverseMass <= 0 || inertia.x <= 0 || inertia.y <= 0 || inertia.z <= 0)
            throw std::invalid_argument("Invalid High Stakes collision mass or inertia");
        constexpr float kStrongImpactSpeed = 1.0f;
        constexpr float kTurnsPerRadian = 0.15915493667125702f;
        constexpr float kMaximumCollisionRotation = 1.8f;
        if (Length(impulse) > mass * kStrongImpactSpeed) impulse = Scale(impulse, strongImpactScale);
        impulse = Scale(impulse, responseScale);
        Vector3 direction = lever;
        float const leverLength = Length(direction);
        if (leverLength != 0) direction = Scale(direction, 1.0f / leverLength);
        float const inward = -Dot(impulse, direction);
        if (inward > 0) {
            Vector3 const change{(-inward * direction.x) * inverseMass,
                                 (-inward * direction.y) * inverseMass,
                                 (-inward * direction.z) * inverseMass};
            Add(velocity, change);
        }
        if (leverLength != 0) {
            lever = RoadNormalInBody(basis, lever);
            impulse = RoadNormalInBody(basis, impulse);
            Vector3 torque = Cross(lever, impulse);
            torque.x /= (lever.y * lever.y + lever.z * lever.z) * mass + inertia.x;
            torque.y /= (lever.z * lever.z + lever.x * lever.x) * mass + inertia.y;
            torque.z /= (lever.y * lever.y + lever.x * lever.x) * mass + inertia.z;
            Add(angularVelocity, Scale(Transform(torque, basis), kTurnsPerRadian));
        }
        angularVelocity.x = std::clamp(angularVelocity.x, -kMaximumCollisionRotation, kMaximumCollisionRotation);
        angularVelocity.y = std::clamp(angularVelocity.y, -kMaximumCollisionRotation, kMaximumCollisionRotation);
        angularVelocity.z = std::clamp(angularVelocity.z, -kMaximumCollisionRotation, kMaximumCollisionRotation);
        return Length(impulse) * inverseMass;
    }
    ContactResult ResolvePointContact(Vector3 &position, Vector3 &velocity,
        Vector3 &angularVelocity, Matrix3 const &basis, Vector3 const &contact,
        Vector3 const &planePoint, Vector3 const &normal, float mass, float inverseMass,
        Vector3 const &inertia, float bodyResponse, float surfaceResponse) {
        float const distance = Dot(Subtract(contact, planePoint), normal);
        if (distance < 0) Add(position, Scale(normal, -distance));
        Vector3 const lever = Subtract(contact, position);
        constexpr float kCollisionRadiansPerTurn = 6.2831854820251465f;
        Vector3 momentum = Cross(Scale(angularVelocity, kCollisionRadiansPerTurn), lever);
        Add(momentum, velocity);
        momentum = Scale(momentum, mass);
        float const normalMomentum = Dot(momentum, normal);
        if (normalMomentum >= 0) return {};
        Vector3 const impulse = Scale(normal, -normalMomentum);
        float const before = CollisionEnergy(velocity, angularVelocity, mass, inertia);
        float const impact = ApplyCollisionImpulse(velocity, angularVelocity, basis, impulse, lever,
            mass, inverseMass, inertia, 1.0f, surfaceResponse * bodyResponse);
        if (impact != 0) {
            float const after = CollisionEnergy(velocity, angularVelocity, mass, inertia);
            if (before < after) {
                float const scale = std::sqrt(before / after);
                velocity = Scale(velocity, scale);
                angularVelocity = Scale(angularVelocity, scale);
            }
            DampCollisionMotion(velocity, angularVelocity, basis, normal);
        }
        return {true, impact, impulse, contact};
    }
    std::array<Vector3, 14> CollisionHull(Vector3 const &h, unsigned shape, bool fullHull) {
        std::array<Vector3,14> vertices{};
        float const bottom = fullHull ? -h.y : 0;
        vertices[0] = {-h.x,bottom,h.z}; vertices[1] = {h.x,bottom,h.z};
        vertices[2] = {h.x,bottom,-h.z}; vertices[3] = {-h.x,bottom,-h.z};
        if (fullHull) {
            vertices[4] = {-h.x,h.y,h.z}; vertices[5] = {h.x,h.y,h.z};
            vertices[6] = {h.x,h.y,-h.z}; vertices[7] = {-h.x,h.y,-h.z};
            if (shape == 1) {
                float const front = ClassicPhysics::MultiplyOriginalConstant(h.z,.8);
                vertices[4] = {-h.x * .75f,h.y * .5f,front};
                vertices[5] = {h.x * .75f,h.y * .5f,front};
                vertices[6].z = -front; vertices[7].z = -front;
            } else if (shape == 2) {
                for (unsigned i = 4; i < 8; ++i) vertices[i] = {0,h.y,0};
            }
            constexpr unsigned faces[6][4]{{0,1,4,5},{2,3,6,7},{0,3,4,7},
                                           {1,2,5,6},{4,5,6,7},{0,1,2,3}};
            for (unsigned face = 0; face < 6; ++face) {
                auto v = vertices[faces[face][0]];
                for (unsigned corner = 1; corner < 4; ++corner) Add(v,vertices[faces[face][corner]]);
                vertices[8 + face] = Scale(v,.25f);
            }
        } else {
            vertices[4] = {0,0,h.z}; vertices[5] = {0,0,-h.z};
            vertices[6] = {-h.x,0,0}; vertices[7] = {h.x,0,0};
        }
        return vertices;
    }
    ContactResult ResolveBodyPlane(Vector3 &position, Vector3 &velocity,
        Vector3 &angularVelocity, Matrix3 const &basis, Vector3 const &h, unsigned shape,
        bool airborne, float alignment, Vector3 const &point, Vector3 const &normal,
        float mass, float inverseMass, Vector3 const &inertia, float bodyResponse,
        float surfaceResponse, float distanceThreshold) {
        bool const fullHull = airborne || std::abs(alignment) <= .5f;
        auto const vertices = CollisionHull(h, shape, fullHull);
        unsigned const count = fullHull ? 14 : 8;
        float nearest = distanceThreshold;
        Vector3 contact{};
        for (unsigned i = 0; i < count; ++i) {
            auto world = Transform(vertices[i],basis);
            Add(world,position);
            float const distance = Dot(Subtract(world,point),normal);
            if (distance < nearest) { nearest = distance; contact = world; }
        }
        ContactResult result;
        if (nearest < distanceThreshold)
            result = ResolvePointContact(position,velocity,angularVelocity,basis,contact,point,normal,
                                         mass,inverseMass,inertia,bodyResponse,surfaceResponse);
        constexpr float kMaximumCollisionRotation = 1.8f;
        angularVelocity.x = std::clamp(angularVelocity.x,-kMaximumCollisionRotation,kMaximumCollisionRotation);
        angularVelocity.y = std::clamp(angularVelocity.y,-kMaximumCollisionRotation,kMaximumCollisionRotation);
        angularVelocity.z = std::clamp(angularVelocity.z,-kMaximumCollisionRotation,kMaximumCollisionRotation);
        return result;
    }
}
