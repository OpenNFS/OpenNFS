#pragma once
#include "NFS3RigidBody.h"

namespace OpenNFS::NFS3 {
    struct CollisionVehicle {
        Vector3 position{};
        Matrix3 basis{kIdentityBasis};
        Vector3 halfExtents{};
        MotionState motion{};
        float mass{}, inverseMass{}, rotationInertia{};
        std::uint16_t airborne{};
        float impact{};
    };
    // 0x00430c80: original ordered face/corner tests, bounded separation,
    // and two-body momentum response. Caller supplies broad-phase candidates.
    void ResolveVehicleCollision(CollisionVehicle &first, CollisionVehicle &second);
} // namespace OpenNFS::NFS3
