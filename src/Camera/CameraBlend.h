#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

namespace OpenNFS {
    struct CameraBlendPose { glm::vec3 position; glm::mat4 view; };
    inline CameraBlendPose BlendCamera(glm::mat4 const &fromView, glm::mat4 const &toView, float fraction) {
        float const linear = std::clamp(fraction, 0.f, 1.f);
        float const blend = linear * linear * (3.f - 2.f * linear);
        auto const from = glm::inverse(fromView), to = glm::inverse(toView);
        auto const position = glm::mix(glm::vec3(from[3]), glm::vec3(to[3]), blend);
        auto const rotation = glm::slerp(glm::normalize(glm::quat_cast(glm::mat3(from))),
                                       glm::normalize(glm::quat_cast(glm::mat3(to))), blend);
        return {position, glm::inverse(glm::translate(glm::mat4(1), position) * glm::mat4_cast(rotation))};
    }
}
