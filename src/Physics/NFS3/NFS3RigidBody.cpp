#include "NFS3RigidBody.h"
#include "NFS3Float.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    std::array<Vector3, 4> TireSurfaceProbePoints(Vector3 const &position, Vector3 const &velocity,
                                                Matrix3 const &body, Vector3 const &half) {
        Vector3 const center{position.x + velocity.x * kTickSeconds, position.y + velocity.y * kTickSeconds,
                             position.z + velocity.z * kTickSeconds};
        std::array<Vector3, 4> result;
        for (unsigned i = 0; i < 4; ++i) {
            Vector3 const local{(i == 1 || i == 2 ? half.x : -half.x) * 0.75f,
                                -half.y, (i < 2 ? half.z : -half.z) * 0.5f};
            auto const offset = Transform(local, body);
            result[i] = {center.x + offset.x, center.y + offset.y, center.z + offset.z};
        }
        return result;
    }
    std::array<Vector3, 4> WheelContactPoints(Vector3 const &position, Matrix3 const &roadBasis,
        Vector3 const &normal, Vector3 const &half, float alignment, float clearance, float roadHeight) {
        Vector3 const forward{roadBasis[6] * half.z, roadBasis[7] * half.z, roadBasis[8] * half.z};
        Vector3 const right{roadBasis[0] * half.x, roadBasis[1] * half.x, roadBasis[2] * half.x};
        Vector3 center{position.x, roadHeight, position.z};
        if (alignment > 0.8f) {
            float const depth = -half.y - clearance;
            center = {position.x + normal.x * depth, position.y + normal.y * depth, position.z + normal.z * depth};
        }
        Vector3 const front{center.x + forward.x, center.y + forward.y, center.z + forward.z};
        Vector3 const rear{center.x - forward.x, center.y - forward.y, center.z - forward.z};
        return {{{front.x - right.x, front.y - right.y, front.z - right.z},
                 {front.x + right.x, front.y + right.y, front.z + right.z},
                 {rear.x - right.x, rear.y - right.y, rear.z - right.z},
                 {rear.x + right.x, rear.y + right.y, rear.z + right.z}}};
    }
    namespace {
        Vector3 Scale(Vector3 const &v, float factor) { return {v.x * factor, v.y * factor, v.z * factor}; }
        float Length(Vector3 const &v) { return std::sqrt((v.x * v.x + v.y * v.y) + v.z * v.z); }
        void Add(Vector3 &v, Vector3 const &other) { v.x += other.x; v.y += other.y; v.z += other.z; }
        void Limit(Vector3 &v, float limit) {
            v.x = std::clamp(v.x, -limit, limit);
            v.y = std::clamp(v.y, -limit, limit);
            v.z = std::clamp(v.z, -limit, limit);
        }
    }
    float Dot(Vector3 const &a, Vector3 const &b) { return (a.x * b.x + a.y * b.y) + a.z * b.z; }
    Vector3 Cross(Vector3 const &a, Vector3 const &b) {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }
    float Normalize(Vector3 &v) {
        float const length = Length(v);
        if (length != 0) v = Scale(v, 1.0f / length);
        return length;
    }
    Vector3 Transform(Vector3 const &v, Matrix3 const &m) {
        return {(v.x * m[0] + v.y * m[3]) + v.z * m[6],
                (v.x * m[1] + v.y * m[4]) + v.z * m[7],
                (v.x * m[2] + v.y * m[5]) + v.z * m[8]};
    }
    Vector3 InverseTransform(Vector3 const &v, Matrix3 const &m) {
        return {(v.x * m[0] + v.y * m[1]) + v.z * m[2],
                (v.x * m[3] + v.y * m[4]) + v.z * m[5],
                (v.x * m[6] + v.y * m[7]) + v.z * m[8]};
    }
    Matrix3 Multiply(Matrix3 const &left, Matrix3 const &right) {
        Matrix3 result{};
        for (unsigned column = 0; column < 3; ++column) {
            Vector3 const v = Transform({right[column * 3], right[column * 3 + 1], right[column * 3 + 2]}, left);
            result[column * 3] = v.x; result[column * 3 + 1] = v.y; result[column * 3 + 2] = v.z;
        }
        return result;
    }
    Matrix3 RotationIncrement(Vector3 const &turns, float &accumulatedTurns) {
        constexpr double kOriginalRadiansPerTurn = 6.283184714;
        auto trig = [](float angle) {
            float const radians = MultiplyOriginalConstant(angle, kOriginalRadiansPerTurn);
            return std::array<float, 2>{static_cast<float>(std::sin(static_cast<double>(radians))),
                                        static_cast<float>(std::cos(static_cast<double>(radians)))};
        };
        accumulatedTurns = ((std::abs(turns.x) + std::abs(turns.y)) + std::abs(turns.z)) + accumulatedTurns;
        auto const y = trig(turns.y);
        Matrix3 result{y[1], 0, -y[0], 0, 1, 0, y[0], 0, y[1]};
        if (turns.x != 0) {
            auto const x = trig(turns.x);
            result = Multiply(result, {1, 0, 0, 0, x[1], x[0], 0, -x[0], x[1]});
        }
        if (turns.z != 0) {
            auto const z = trig(turns.z);
            result = Multiply({z[1], z[0], 0, -z[0], z[1], 0, 0, 0, 1}, result);
        }
        return result;
    }
    Matrix3 BlendRoadFrames(Matrix3 const &first, Matrix3 const &second, float fraction) {
        auto quaternion = [](Matrix3 const &m) {
            std::array<float, 4> q{};
            float const trace = (m[0] + m[4]) + m[8];
            if (trace > 0) {
                float const root = std::sqrt(trace + 1.0f);
                float const scale = 0.5f / root;
                q = {(m[5] - m[7]) * scale, (m[6] - m[2]) * scale, (m[1] - m[3]) * scale, root * 0.5f};
            } else {
                unsigned i = m[0] < m[4] ? 1 : 0;
                if (m[i * 4] < m[8]) i = 2;
                unsigned const j = (i + 1) % 3, k = (j + 1) % 3;
                float root = std::sqrt((m[i * 4] - (m[j * 4] + m[k * 4])) + 1.0f);
                q[i] = root * 0.5f;
                if (root != 0) root = 0.5f / root;
                q[j] = (m[i * 3 + j] + m[j * 3 + i]) * root;
                q[k] = (m[i * 3 + k] + m[k * 3 + i]) * root;
                q[3] = (m[j * 3 + k] - m[k * 3 + j]) * root;
            }
            return q;
        };
        auto const a = quaternion(first);
        auto b = quaternion(second);
        float cosine = ((a[1] * b[1] + a[0] * b[0]) + a[2] * b[2]) + a[3] * b[3];
        if (cosine < 0) { cosine = -cosine; for (auto &value : b) value = -value; }
        float left = 1.0f - fraction, right = fraction;
        if (1.0f - cosine > 0.0001) {
            // Watcom acos (0x004f9482) rounds 1-cos² and its square root
            // before FPATAN, then rounds pi/2-atan back to PC=24.
            float const root = std::sqrt(1.0f - cosine * cosine);
            float const angle = static_cast<float>(1.57079632679489661923 - std::atan2(static_cast<double>(cosine), static_cast<double>(root)));
            float const reciprocal = static_cast<float>(1.0 / std::sin(static_cast<double>(angle)));
            float const leftAngle = MultiplyOriginalConstant(left, angle);
            float const rightAngle = MultiplyOriginalConstant(right, angle);
            left = MultiplyOriginalConstant(reciprocal, std::sin(static_cast<double>(leftAngle)));
            right = MultiplyOriginalConstant(reciprocal, std::sin(static_cast<double>(rightAngle)));
        }
        std::array<float, 4> q;
        for (unsigned i = 0; i < 4; ++i) q[i] = a[i] * left + b[i] * right;
        float const y2 = q[1] * 2.0f, z2 = q[2] * 2.0f;
        float const wx2 = (q[3] * q[0]) * 2.0f;
        float const noX = 1.0f - (q[0] * q[0]) * 2.0f;
        return {(1.0f - q[1] * y2) - q[2] * z2, q[0] * y2 + q[3] * z2, q[0] * z2 - q[3] * y2,
                q[0] * y2 - q[3] * z2, noX - q[2] * z2, q[1] * z2 + wx2,
                q[0] * z2 + q[3] * y2, q[1] * z2 - wx2, noX - q[1] * y2};
    }
    Matrix3 BuildRoadBasis(Matrix3 const &body, Vector3 const &normal, float alignment, bool playerCar) {
        Matrix3 result = body;
        result[3] = normal.x; result[4] = normal.y; result[5] = normal.z;
        if (!playerCar && alignment > 0.9f) return result;
        Vector3 right{body[0], body[1], body[2]};
        Vector3 forward{body[6], body[7], body[8]};
        if (alignment < 0.5f && std::abs(Dot(right, normal)) > 0.5f) {
            right = Cross(normal, forward);
            (void)Normalize(right);
            forward = Cross(right, normal);
            (void)Normalize(forward);
        } else {
            forward = Cross(right, normal);
            (void)Normalize(forward);
            right = Cross(normal, forward);
            (void)Normalize(right);
        }
        result[0] = right.x; result[1] = right.y; result[2] = right.z;
        result[6] = forward.x; result[7] = forward.y; result[8] = forward.z;
        return result;
    }
    void Orthonormalize(Matrix3 &basis) {
        constexpr std::array<float, 10> kInverseSquareRootSeries{
            1, -0.5f, 0.375f, -0.3125f, 0.2734375f, -0.24609375f, 0.2255859375f,
            -0.20947265625f, 0.196380615234375f, -0.1854705810546875f};
        Matrix3 const transpose{basis[0], basis[3], basis[6], basis[1], basis[4], basis[7], basis[2], basis[5], basis[8]};
        Matrix3 error = Multiply(basis, transpose);
        for (unsigned i = 0; i < 9; ++i) error[i] -= kIdentityBasis[i];
        Matrix3 power = kIdentityBasis;
        Matrix3 correction = kIdentityBasis;
        for (unsigned term = 1; term < kInverseSquareRootSeries.size(); ++term) {
            power = Multiply(error, power);
            for (unsigned i = 0; i < 9; ++i) correction[i] += power[i] * kInverseSquareRootSeries[term];
        }
        basis = Multiply(correction, basis);
    }
    void IntegrateOrientation(Matrix3 &basis, Vector3 const &angularVelocity,
                               float &accumulatedTurns, std::uint8_t &normalizationTicks) {
        Vector3 const turns = Scale(angularVelocity, kPositionStepSeconds);
        Matrix3 const increment = RotationIncrement(turns, accumulatedTurns);
        if (turns.x == 0 && turns.y == 0 && turns.z == 0) return;
        basis = Multiply(increment, basis);
        bool normalize = accumulatedTurns > 0.03125;
        if (!normalize) normalize = --normalizationTicks == 0;
        if (normalize) {
            Orthonormalize(basis);
            accumulatedTurns = 0;
            normalizationTicks = 64;
        }
    }
    void IntegratePosition(Vector3 &position, Vector3 const &velocity) { Add(position, Scale(velocity, kPositionStepSeconds)); }
    float BoxPlaneClearance(Vector3 const &position, Matrix3 const &basis, Vector3 const &half,
                             Vector3 const &point, Vector3 const &normal) {
        Vector3 const projection = InverseTransform(normal, basis);
        float const x = projection.x * half.x;
        float const y = projection.y * half.y;
        float const z = projection.z * half.z;
        float const supportX = x >= 0 ? -1.0f * x : x;
        float const supportY = y >= 0 ? -1.0f * y : y;
        float const supportZ = z >= 0 ? -1.0f * z : z;
        return ((supportY + supportX) + supportZ) + Dot(normal, {position.x - point.x, position.y - point.y, position.z - point.z});
    }
    float RoadHeight(Vector3 const &position, Matrix3 const &basis, Vector3 const &point) {
        if (basis[4] <= 0.1f) return -32000.0f;
        Vector3 local = InverseTransform({position.x - point.x, position.y - point.y, position.z - point.z}, basis);
        local.y = 0;
        return Transform(local, basis).y + point.y;
    }
    void LimitCollisionRotation(Vector3 &angularVelocity) { Limit(angularVelocity, 1.8f); }
    void LimitAirborneRotation(Vector3 &angularVelocity) { Limit(angularVelocity, 2.4f); }
    void DampCollisionMotion(MotionState &motion, Matrix3 const &basis, Vector3 const &normal) {
        constexpr float kCollisionFriction = 0.958f;
        constexpr float kFrictionSpeedThreshold = 22.0f;
        Vector3 velocity = InverseTransform(motion.velocity, basis);
        Vector3 angular = InverseTransform(motion.angularVelocity, basis);
        Vector3 const localNormal = InverseTransform(normal, basis);
        Vector3 projection = Scale(localNormal, Dot(velocity, localNormal));
        Vector3 tangent{velocity.x - projection.x, velocity.y - projection.y, velocity.z - projection.z};
        if (std::abs(tangent.x) > kFrictionSpeedThreshold) tangent.x *= kCollisionFriction;
        if (std::abs(tangent.y) > kFrictionSpeedThreshold) tangent.y *= kCollisionFriction;
        if (std::abs(tangent.z) > kFrictionSpeedThreshold) {
            float const alignment = Dot({basis[3], basis[4], basis[5]}, normal);
            tangent.z = alignment > 0.9 ? MultiplyOriginalConstant(tangent.z, 0.975) : tangent.z * kCollisionFriction;
        }
        velocity = {tangent.x + projection.x, tangent.y + projection.y, tangent.z + projection.z};
        projection = Scale(localNormal, Dot(angular, localNormal));
        tangent = {angular.x - projection.x, angular.y - projection.y, angular.z - projection.z};
        projection = Scale(projection, kCollisionFriction);
        angular = {tangent.x + projection.x, tangent.y + projection.y, tangent.z + projection.z};
        motion.velocity = Transform(velocity, basis);
        motion.angularVelocity = Transform(angular, basis);
    }
    float ResolvePointContact(Vector3 &position, MotionState &motion, Matrix3 const &basis,
                                Vector3 const &contact, Vector3 const &planePoint, Vector3 const &normal,
                                float mass, float inverseMass, float rotationInertia) {
        float const distance = Dot({contact.x - planePoint.x, contact.y - planePoint.y, contact.z - planePoint.z}, normal);
        if (distance < 0) Add(position, Scale(normal, -distance));
        Vector3 const lever{contact.x - position.x, contact.y - position.y, contact.z - position.z};
        constexpr float kCollisionRadiansPerTurn = 6.28318452835083f; // 0x40c90fd9
        Vector3 velocity = Cross(Scale(motion.angularVelocity, kCollisionRadiansPerTurn), lever);
        Add(velocity, motion.velocity);
        float const normalMomentum = Dot(Scale(velocity, mass), normal);
        if (normalMomentum >= 0) return 0;
        float const impact = ApplyCollisionImpulse(motion, Scale(normal, -normalMomentum), lever,
                                                    mass, inverseMass, rotationInertia, 1.0f);
        if (impact != 0) DampCollisionMotion(motion, basis, normal);
        return impact;
    }
    float ApplyCollisionImpulse(MotionState &motion, Vector3 impulse, Vector3 lever,
                                 float mass, float inverseMass, float rotationInertia, float responseScale) {
        if (mass <= 0 || inverseMass <= 0 || rotationInertia <= 0) throw std::invalid_argument("Invalid NFS3 collision mass or inertia");
        constexpr float kStrongImpactSpeed = 5.0f;
        constexpr float kStrongImpactScale = 0.75f;
        constexpr double kOriginalTurnsPerRadian = 0.159154958;
        if (Length(impulse) > mass * kStrongImpactSpeed) impulse = Scale(impulse, kStrongImpactScale);
        float const leverLength = Normalize(lever);
        float linearResponse = (-Dot(impulse, lever) * responseScale) * inverseMass;
        if (linearResponse > 0) {
            Vector3 direction = impulse;
            (void)Normalize(direction);
            Add(motion.velocity, Scale(direction, linearResponse));
        } else linearResponse = 0;
        float angularResponse = 0;
        if (leverLength != 0) {
            Vector3 const torque = Cross(lever, impulse);
            angularResponse = responseScale * (Length(torque) * inverseMass);
            float const angularScale = MultiplyOriginalConstant((1.0f / rotationInertia) * responseScale, kOriginalTurnsPerRadian) * inverseMass;
            Add(motion.angularVelocity, Scale(torque, angularScale));
        }
        LimitCollisionRotation(motion.angularVelocity);
        return linearResponse + angularResponse;
    }
    float ResolveBodyPlane(Vector3 &position, MotionState &motion, Matrix3 const &basis,
                            Vector3 const &h, Vector3 const &point, Vector3 const &normal,
                            float mass, float inverseMass, float inertia, bool airborne, float threshold) {
        float const bottom = airborne ? -h.y : 0;
        float const front = MultiplyOriginalConstant(h.z, 0.8);
        std::array<Vector3, 8> const corners{{{-h.x,bottom,h.z},{h.x,bottom,h.z},{h.x,bottom,-h.z},{-h.x,bottom,-h.z},
            {-h.x * 0.75f,h.y * 0.5f,front},{h.x * 0.75f,h.y * 0.5f,front},{h.x,h.y,-front},{-h.x,h.y,-front}}};
        float nearest = threshold;
        Vector3 contact{};
        for (unsigned i = 0; i < (airborne ? 8u : 4u); ++i) {
            auto world = Transform(corners[i], basis);
            Add(world, position);
            float const distance = Dot({world.x - point.x, world.y - point.y, world.z - point.z}, normal);
            if (distance < nearest) { nearest = distance; contact = world; }
        }
        float impact = 0;
        if (nearest < threshold) impact = ResolvePointContact(position, motion, basis, contact, point, normal, mass, inverseMass, inertia);
        LimitCollisionRotation(motion.angularVelocity);
        return impact;
    }
}
