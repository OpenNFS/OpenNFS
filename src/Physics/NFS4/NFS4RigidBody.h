#pragma once

#include "../Shared/BodyTypes.h"
#include <cstdint>

namespace OpenNFS::NFS4 {
    using ClassicPhysics::Vector3;
    using ClassicPhysics::Matrix3;
    using ClassicPhysics::kIdentityBasis;
    inline constexpr float kPositionStepSeconds = 1.0f / 64.0f;
    [[nodiscard]] float Dot(Vector3 const &a, Vector3 const &b);
    [[nodiscard]] Vector3 Transform(Vector3 const &v, Matrix3 const &basis);
    [[nodiscard]] float BodyCollisionEnergy(Vector3 const &velocity, Vector3 const &angularVelocity,
                                            float mass, Vector3 const &inertia); // 0x0045b1a0

    // 0x004f6850. The simulation dispatcher owns the active-body check.
    void IntegratePosition(Vector3 &position, Vector3 const &velocity);
    void RotateBasis(Matrix3 &basis, Vector3 const &turns); // 0x004f6dd0 + 0x0054b9e0, without normalization
    // 0x004f6ef0, through the 32/64 Hz callbacks at 0x004f7000/0x004f7020.
    // Call only for an active body after the race-start gate.
    void IntegrateOrientation(Matrix3 &basis, Vector3 const &angularVelocity,
                              float &accumulatedTurns, std::uint8_t &normalizationTicks,
                              unsigned frequency);
    [[nodiscard]] Vector3 RoadNormalInBody(Matrix3 const &basis, Vector3 const &normal); // 0x004f3640
    [[nodiscard]] float BoxPlaneClearance(Vector3 const &position, Matrix3 const &basis,
        Vector3 const &half, Vector3 const &point, Vector3 const &normal); // 0x004f3fc0, box shapes
    void LimitAirborneRotation(Vector3 &angularVelocity); // 0x004f5f20
    [[nodiscard]] std::array<Vector3, 14> CollisionHull(Vector3 const &half, unsigned shape,
                                                       bool fullHull); // 0x0045dc20 / 0x0045ba50
    // 0x0045ab20. Inertia stores the three principal moments (car+0x64).
    [[nodiscard]] float ApplyCollisionImpulse(Vector3 &velocity, Vector3 &angularVelocity,
        Matrix3 const &basis, Vector3 impulse, Vector3 lever, float mass, float inverseMass,
        Vector3 const &inertia, float responseScale, float strongImpactScale);
    struct ContactResult {
        bool approaching{};
        float impact{};
        Vector3 impulse{};
        Vector3 contact{};
    };
    // 0x0045b200. The caller records collision events when impact is nonzero.
    [[nodiscard]] ContactResult ResolvePointContact(Vector3 &position, Vector3 &velocity,
        Vector3 &angularVelocity, Matrix3 const &basis, Vector3 const &contact,
        Vector3 const &planePoint, Vector3 const &normal, float mass, float inverseMass,
        Vector3 const &inertia, float bodyResponse, float surfaceResponse);
    [[nodiscard]] ContactResult ResolveBodyPlane(Vector3 &position, Vector3 &velocity,
        Vector3 &angularVelocity, Matrix3 const &basis, Vector3 const &half, unsigned shape,
        bool airborne, float alignment, Vector3 const &point, Vector3 const &normal,
        float mass, float inverseMass, Vector3 const &inertia, float bodyResponse,
        float surfaceResponse, float distanceThreshold); // 0x0045ba50
}
