#pragma once
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace OpenNFS {
    struct RearView {
        glm::vec3 position;
        glm::mat4 view, projection;
    };
    inline RearView MakeRearView(glm::vec3 bodyPosition, glm::quat orientation, float roofHeight, float aspect) {
        auto const up = orientation * glm::vec3(0, 1, 0);
        auto const rear = orientation * glm::vec3(0, 0, -1);
        auto const eye = bodyPosition + up * roofHeight;
        constexpr float horizontalFovDegrees = 70.f;
        float const verticalFov = 2.f * std::atan(std::tan(glm::radians(horizontalFovDegrees) * .5f) / aspect);
        return {eye, glm::lookAt(eye, eye + rear, up), glm::perspective(verticalFov, aspect, .1f, 800.f)};
    }
}
