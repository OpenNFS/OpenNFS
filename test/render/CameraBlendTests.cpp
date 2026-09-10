#include "../../src/Camera/CameraBlend.h"
#include <stdexcept>

int main() {
    auto require = [](bool ok) { if (!ok) throw std::runtime_error("Camera blend regression"); };
    glm::vec3 const side{10, 2, 0}, behind{0, 2, -10}, target{0, 1, 0};
    auto const from = glm::lookAt(side, target, glm::vec3(0, 1, 0));
    auto const to = glm::lookAt(behind, target, glm::vec3(0, 1, 0));
    require(glm::distance(OpenNFS::BlendCamera(from, to, 0).position, side) < .0001f);
    require(glm::distance(OpenNFS::BlendCamera(from, to, 1).position, behind) < .0001f);
    auto previous = side;
    for (unsigned tick = 0; tick <= 48; ++tick) {
        auto const pose = OpenNFS::BlendCamera(from, to, tick / 48.f);
        require(glm::distance(previous, pose.position) < .5f);
        require(std::abs(glm::determinant(glm::mat3(pose.view)) - 1.f) < .0001f);
        previous = pose.position;
    }
    auto const final = OpenNFS::BlendCamera(from, to, 2).view;
    for (int column=0; column<4; ++column)
        for (int row=0; row<4; ++row) require(std::abs(final[column][row]-to[column][row]) < .0001f);
}
