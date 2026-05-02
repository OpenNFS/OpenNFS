#include "../../src/Audio/NFS4/CameraListener.h"
#include "../../src/Audio/NFS4/SpeakerLevels.h"
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <stdexcept>

int main() {
    using namespace OpenNFS::NFS4;
    try {
        for (unsigned turn = 0; turn < 16; ++turn) {
            float const yaw = turn * 0.3926990817f;
            glm::vec3 const position{13, 8, -21}, forward{std::sin(yaw), 0, std::cos(yaw)};
            auto const right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));
            auto const listener = ListenerFromView(position, glm::lookAt(position, position + forward, glm::vec3(0, 1, 0)));
            for (int side : {-1, 1}) {
                auto const source = OriginalAudioVector(position + right * float(side * 10));
                auto const pan = ListenerPan(listener.position, listener.right, listener.forward, source, false);
                auto const levels = StereoSpeakerLevels(pan, 100);
                if (side > 0 ? levels.right <= levels.left : levels.left <= levels.right)
                    throw std::runtime_error("Camera reflection reversed the stereo image");
                if (ListenerDistance(listener.position, source) != 10)
                    throw std::runtime_error("Camera reflection changed listener distance");
                AudioVector const velocity{30, -2, 40};
                if (ListenerDoppler(listener.position, source, &velocity, &velocity) != 65536)
                    throw std::runtime_error("Co-moving source/listener shifted pitch");
            }
        }
        return 0;
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
