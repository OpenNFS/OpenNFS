#pragma once

#include "CollisionMasks.h"
#include <BulletCollision/CollisionDispatch/btCollisionWorld.h>
#include <optional>

namespace OpenNFS {
    // Keep the query local to the selected road marker so another road level
    // is not chosen merely because it is higher in the world.
    inline std::optional<btVector3> GroundedVehiclePosition(btCollisionWorld const &world, btVector3 const &marker,
                                                          btVector3 const &up, btScalar clearance) {
        constexpr btScalar searchDistance = 2;
        btVector3 const from = marker + up * searchDistance;
        btVector3 const to = marker - up * searchDistance;
        btCollisionWorld::ClosestRayResultCallback hit(from, to);
        hit.m_collisionFilterGroup = COL_RAY;
        hit.m_collisionFilterMask = COL_TRACK;
        world.rayTest(from, to, hit);
        if (!hit.hasHit() || hit.m_hitNormalWorld.dot(up) <= btScalar(0.5)) return std::nullopt;
        return hit.m_hitPointWorld + up * clearance;
    }
}
