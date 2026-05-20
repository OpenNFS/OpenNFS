#pragma once

#include "CanPlayback.h"
#include <glm/glm.hpp>

namespace OpenNFS::NFS3 {
    struct CanView {
        glm::vec3 position;
        glm::mat4 matrix;
    };

    // Race camera 00425640 adds the CAN offset directly to the car position.
    // Playback 0040f940 changes [right, back, up] into [right, up, forward].
    // OpenGL needs back again, and OpenNFS reflects original world X. Reflect
    // every axis once; an additional right-axis negation would mirror the view.
    [[nodiscard]] inline CanView MakeCanView(CanPose const &pose, glm::vec3 carPosition) {
        auto reflect = [](float x, float y, float z) { return glm::vec3(-x, y, z); };
        auto const &b = pose.basis;
        glm::vec3 const right = reflect(b[0], b[1], b[2]);
        glm::vec3 const up = reflect(b[6], b[7], b[8]);
        glm::vec3 const back = reflect(b[3], b[4], b[5]);
        CanView view;
        view.position = carPosition + reflect(pose.position[0], pose.position[1], pose.position[2]);
        // Retain the original blended basis, including its non-unit lengths.
        // lookAt would normalize it and change the recovered animation.
        view.matrix = glm::mat4{
            right.x, up.x, back.x, 0.f,
            right.y, up.y, back.y, 0.f,
            right.z, up.z, back.z, 0.f,
            -glm::dot(right, view.position), -glm::dot(up, view.position), -glm::dot(back, view.position), 1.f};
        return view;
    }
}
