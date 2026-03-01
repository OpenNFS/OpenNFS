#pragma once

#include "NFS3Dynamics.h"

namespace OpenNFS::NFS3 {
    using Matrix3 = std::array<float, 9>; // Column-major original storage.
    inline constexpr Matrix3 kIdentityBasis{1, 0, 0, 0, 1, 0, 0, 0, 1};
    inline constexpr float kPositionStepSeconds = 1.0f / 64.0f;

    [[nodiscard]] Vector3 Transform(Vector3 const &v, Matrix3 const &basis);
    [[nodiscard]] Vector3 InverseTransform(Vector3 const &v, Matrix3 const &basis);
    [[nodiscard]] float Dot(Vector3 const &a, Vector3 const &b);
    [[nodiscard]] Vector3 Cross(Vector3 const &a, Vector3 const &b);
    [[nodiscard]] float Normalize(Vector3 &v);
    [[nodiscard]] Matrix3 Multiply(Matrix3 const &left, Matrix3 const &right);
    [[nodiscard]] Matrix3 BlendRoadFrames(Matrix3 const &first, Matrix3 const &second, float fraction); // 0x004b7680
    [[nodiscard]] Matrix3 RotationIncrement(Vector3 const &turns, float &accumulatedTurns); // 0x004a2cc0
    [[nodiscard]] Matrix3 BuildRoadBasis(Matrix3 const &bodyBasis, Vector3 const &roadNormal,
                                        float alignment, bool playerCar); // 0x004a0f30
    void Orthonormalize(Matrix3 &basis); // 0x004b7840, ten-term correction
    void IntegrateOrientation(Matrix3 &basis, Vector3 const &angularVelocity,
                               float &accumulatedTurns, std::uint8_t &normalizationTicks); // 0x004a2e20

    // 0x004a2c60. Activation is controlled by the caller.
    void IntegratePosition(Vector3 &position, Vector3 const &velocity);
    // 0x004a0440: signed distance from the oriented body's lowest support point
    // to a road plane. Negative means penetration.
    [[nodiscard]] float BoxPlaneClearance(Vector3 const &position, Matrix3 const &bodyBasis,
                                          Vector3 const &halfExtents, Vector3 const &planePoint, Vector3 const &planeNormal);
    // 0x004a00d0 / 0x004968a0: project into the road frame, zero its vertical
    // component, transform back, then return height. Not a vertical ray equation.
    [[nodiscard]] float RoadHeight(Vector3 const &position, Matrix3 const &roadBasis, Vector3 const &planePoint);
    [[nodiscard]] std::array<Vector3, 4> WheelContactPoints(Vector3 const &position, Matrix3 const &roadBasis,
        Vector3 const &normal, Vector3 const &half, float alignment, float clearance, float roadHeight); // 0x004a1090
    [[nodiscard]] std::array<Vector3, 4> TireSurfaceProbePoints(Vector3 const &position, Vector3 const &velocity,
        Matrix3 const &body, Vector3 const &half); // 0x004299a0
    // 0x0042e820: original linear/angular collision response. Rotation is in
    // turns per second, and rotationInertia is original car+0x120.
    [[nodiscard]] float ApplyCollisionImpulse(MotionState &motion, Vector3 impulse, Vector3 lever,
                                              float mass, float inverseMass, float rotationInertia, float responseScale);
    void LimitCollisionRotation(Vector3 &angularVelocity); // 0x0042e720
    void LimitAirborneRotation(Vector3 &angularVelocity); // 0x004a20c0
    void DampCollisionMotion(MotionState &motion, Matrix3 const &bodyBasis, Vector3 const &normal); // 0x0042e9c0
    [[nodiscard]] float ResolvePointContact(Vector3 &position, MotionState &motion, Matrix3 const &bodyBasis,
                                            Vector3 const &contactPoint, Vector3 const &planePoint, Vector3 const &normal,
                                            float mass, float inverseMass, float rotationInertia); // 0x0042ee10
    [[nodiscard]] float ResolveBodyPlane(Vector3 &position, MotionState &motion, Matrix3 const &bodyBasis,
                                         Vector3 const &half, Vector3 const &point, Vector3 const &normal,
                                         float mass, float inverseMass, float rotationInertia,
                                         bool airborne, float distanceThreshold); // 0x0042efe0
}
