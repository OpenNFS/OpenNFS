#pragma once

#include "NFS3RigidBody.h"

namespace OpenNFS::NFS3 {
    inline constexpr float kGravityPerHandlingTick = -0.3065625f;
    inline constexpr float kContactNormalSpeedThreshold = 0.5f;
    inline constexpr float kSteepRoadNormalY = 0.87f;

    // Original 0x004a2260. The downforce parameter is CARP's body downforce,
    // distinct from the tire-grip downforce multiplier in the handling stage.
    void ApplyBodyAerodynamics(MotionState &motion, Matrix3 const &body,
                               float alignment, float speed, float downforce,
                               bool airborne, bool playerCar, bool trafficCar);
    // Grounded branch of 0x004a2830, after the contact frame has been updated.
    void ApplyRoadGravity(Vector3 &velocity, Matrix3 const &road,
                          float roadNormalY, float alignment, bool airborne);
    void DampOverturnedBody(MotionState &motion, Matrix3 const &body, Vector3 const &normal,
                            float alignment, float clearance, bool airborne); // 0x004aa8e7
    // Tail of 0x004a1610, after its forward-looking polygon query has selected
    // the response frame. The query may blend the frame or resolve an impact.
    void ResolveGroundContact(Vector3 &position, MotionState &motion,
                              Matrix3 const &body, Matrix3 const &contactFrame,
                              Vector3 normal, float alignment, float &clearance);
}
