#pragma once
#include <array>
#include <cmath>
#include <optional>
#include <glm/vec3.hpp>

namespace OpenNFS {
    // Original HS 004cccf0, before projection. Camera depth is positive.
    inline std::optional<std::array<glm::vec3,4>> MakeSunQuad(glm::vec3 centre,glm::vec3 up,
                                                            float radius,bool rotates) {
        constexpr double TurnRadians=6.283184714;
        float angle;
        if (rotates) {
            if (centre.z<=0) return std::nullopt;
            angle=centre.x/centre.z;
        } else {
            angle=static_cast<float>(std::atan2(double(up.y-centre.y),double(up.x-centre.x))/TurnRadians);
            angle-=.125f;
        }
        float const radians=static_cast<float>(double(angle)*TurnRadians);
        float const sine=static_cast<float>(std::sin(double(radians))*radius);
        float const cosine=static_cast<float>(std::cos(double(radians))*radius);
        return std::array<glm::vec3,4>{{{centre.x-sine,centre.y+cosine,centre.z},
            {centre.x+cosine,centre.y+sine,centre.z},{centre.x+sine,centre.y-cosine,centre.z},
            {centre.x-cosine,centre.y-sine,centre.z}}};
    }
}
