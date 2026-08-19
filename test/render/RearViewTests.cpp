#include "../../src/Camera/RearView.h"
#include <iostream>
#include <stdexcept>

int main() {
    try {
        auto require = [](bool value) { if (!value) throw std::runtime_error("Rear-view projection mismatch"); };
        for (float aspect : {3.f, 4.f, 5.f}) {
            for (float heading : {0.f, 90.f, 180.f, 270.f}) {
                auto const rotation = glm::angleAxis(glm::radians(heading), glm::vec3(0,1,0));
                auto const view = OpenNFS::MakeRearView({0,0,0}, rotation, 1.f, aspect);
                auto project = [&](glm::vec3 point) { return view.projection * view.view * glm::vec4(rotation * point, 1); };
                auto const behind = project({0,1,-10}), ahead = project({0,1,10});
                require(behind.w > 0 && ahead.w < 0);
                require(std::abs(behind.x / behind.w) < .0001f && std::abs(behind.y / behind.w) < .0001f);
                // Vehicle-local positive X is the left side.
                auto const left = project({2,1,-10}), right = project({-2,1,-10});
                // Looking back reverses X; HUD texture sampling reverses it again.
                require(left.x / left.w > 0 && right.x / right.w < 0);
                auto const boundary = project({10 * std::tan(glm::radians(35.f)), 1, -10});
                require(std::abs(std::abs(boundary.x / boundary.w) - 1.f) < .0001f);
            }
        }
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
