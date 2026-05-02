#pragma once
#include "ListenerGeometry.h"
#include <glm/glm.hpp>

namespace OpenNFS::NFS4 {
    inline AudioVector OriginalAudioVector(glm::vec3 const &value) { return {-value.x, value.y, value.z}; }
    struct CameraListener {
        AudioVector position{}, right{}, forward{};
    };
    // OpenNFS view matrices map world to camera space. Their first/third rows
    // are world-space right/backward; physics reflects the world's X coordinate.
    inline CameraListener ListenerFromView(glm::vec3 const &position, glm::mat4 const &view) {
        return {OriginalAudioVector(position), OriginalAudioVector({view[0][0], view[1][0], view[2][0]}),
                OriginalAudioVector({-view[0][2], -view[1][2], -view[2][2]})};
    }
} // namespace OpenNFS::NFS4
