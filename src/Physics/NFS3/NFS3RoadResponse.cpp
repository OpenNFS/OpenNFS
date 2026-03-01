#include "NFS3RoadResponse.h"
#include "NFS3Float.h"

#include <algorithm>
#include <cmath>

namespace OpenNFS::NFS3 {
    void DampOverturnedBody(MotionState &motion, Matrix3 const &body, Vector3 const &normal,
                            float alignment, float clearance, bool airborne) {
        if (clearance >= 0.20000001788139343f || normal.y < 0.5) return;
        float const up = std::abs(alignment);
        float const right = std::abs(Dot({body[0], body[1], body[2]}, normal));
        float const forward = std::abs(Dot({body[6], body[7], body[8]}, normal));
        if (airborne && up + right <= 0.9f && up + forward <= 0.9f && right + forward <= 0.9f) return;
        auto scale = [](Vector3 const &v, float factor) { return Vector3{v.x * factor, v.y * factor, v.z * factor}; };
        auto projection = scale(normal, Dot(motion.velocity, normal));
        auto tangent = Vector3{motion.velocity.x - projection.x, motion.velocity.y - projection.y, motion.velocity.z - projection.z};
        tangent = scale(tangent, airborne ? 0.98f : 0.94f);
        motion.velocity = {tangent.x + projection.x, tangent.y + projection.y, tangent.z + projection.z};
        projection = scale(normal, Dot(motion.angularVelocity, normal));
        tangent = {motion.angularVelocity.x - projection.x, motion.angularVelocity.y - projection.y, motion.angularVelocity.z - projection.z};
        projection = scale(projection, airborne ? 0.998f : 0.98f);
        motion.angularVelocity = {tangent.x + projection.x, tangent.y + projection.y, tangent.z + projection.z};
    }
    void ApplyBodyAerodynamics(MotionState &motion, Matrix3 const &body,
                               float alignment, float speed, float downforce,
                               bool airborne, bool playerCar, bool trafficCar) {
        if (!trafficCar && alignment > 0.75 && speed > 10.0f) {
            float const forwardSpeed = Dot(motion.velocity, {body[6], body[7], body[8]});
            if (!playerCar) downforce *= 2.0f;
            auto local = InverseTransform(motion.velocity, body);
            if (forwardSpeed > 0) local.y -= downforce * forwardSpeed;
            motion.velocity = Transform(local, body);
        }
        if (!airborne) return;
        float const forwardDrag = trafficCar ? 0.004f : 0.002f;
        auto drag = [&](float velocity, unsigned axis) {
            float const coefficient = (std::abs(body[axis]) * 0.004f + std::abs(body[axis + 3]) * 0.006f)
                                      + forwardDrag * std::abs(body[axis + 6]);
            float force = ((velocity * velocity) * coefficient) * (1.0f / 32.0f);
            if (velocity > 0) force = -force;
            return velocity + force;
        };
        motion.velocity.x = drag(motion.velocity.x, 0);
        motion.velocity.z = drag(motion.velocity.z, 2);
    }
    void ApplyRoadGravity(Vector3 &velocity, Matrix3 const &road,
                          float roadNormalY, float alignment, bool airborne) {
        if (airborne) {
            velocity.y = static_cast<float>(static_cast<double>(velocity.y) + -0.3065625);
            return;
        }
        float const x = road[1] * kGravityPerHandlingTick;
        float const y = road[4] * kGravityPerHandlingTick;
        float const z = road[7] * kGravityPerHandlingTick;
        velocity.x += road[3] * y;
        velocity.y += road[4] * y;
        velocity.z += road[5] * y;
        if (roadNormalY < kSteepRoadNormalY) {
            velocity.x = (road[0] * x + road[6] * z) + velocity.x;
            velocity.y = (road[1] * x + road[7] * z) + velocity.y;
            velocity.z = (road[2] * x + road[8] * z) + velocity.z;
        } else if (alignment >= 0.9000000357627869f) {
            velocity.x += road[6] * z;
            velocity.y += road[7] * z;
            velocity.z += road[8] * z;
        }
    }
    void ResolveGroundContact(Vector3 &position, MotionState &motion,
                              Matrix3 const &body, Matrix3 const &frame,
                              Vector3 normal, float alignment, float &clearance) {
        if (clearance <= 0) {
            normal.x = frame[3];
            normal.z = frame[5];
            position.x += frame[3] * -clearance;
            position.y += frame[4] * -clearance;
            position.z += frame[5] * -clearance;
            clearance = 0;
            auto local = InverseTransform(motion.velocity, frame);
            if (local.y < kContactNormalSpeedThreshold) local.y = 0;
            motion.velocity = Transform(local, frame);
        }
        float const direction = alignment <= 0 ? -1.0f : 1.0f;
        float const roll = direction * body[3] - normal.x;
        float const pitch = normal.z - direction * body[5];
        if (std::abs(alignment) > 0.9f && std::abs(roll) <= 0.02 && std::abs(pitch) <= 0.02) {
            motion.angularVelocity.x = 0;
            motion.angularVelocity.z = 0;
        } else {
            motion.angularVelocity.x = std::clamp(pitch, -0.5f, 0.5f);
            motion.angularVelocity.z = std::clamp(roll, -0.5f, 0.5f);
        }
    }
}
