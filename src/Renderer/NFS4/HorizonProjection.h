#pragma once
#include <cmath>
#include <glm/vec3.hpp>

namespace OpenNFS::NFS4 {
    constexpr unsigned HorizonPanelCount = 16;
    constexpr float HorizonCircumference = 6.283180236816406f;
    constexpr double HorizonAnglePeriod = 6.283184714;

    struct HorizonProjection {
        glm::vec3 bottom, top, next;
        float phase{}; // Original panel-selection angle, in turns.
    };

    // Original 004ca730: a horizontal, camera-facing strip, not a cylinder.
    // Inputs and outputs use original track coordinates. The caller subtracts
    // camera height from bottomHeight before constructing the strip.
    inline HorizonProjection ProjectHorizon(glm::vec3 forward, float radius,
                                             float rotationTurns, float bottomHeight, float height) {
        float const length=std::sqrt(forward.x*forward.x+forward.z*forward.z);
        if (length==0) forward={0,0,1};
        else forward={forward.x/length,0,forward.z/length};
        float phase=static_cast<float>(std::atan2(static_cast<double>(forward.x),
                                                static_cast<double>(forward.z))/HorizonAnglePeriod);
        phase=(phase+0.5f)+rotationTurns;
        if (phase<0 || phase>1) phase-=std::floor(phase);
        float const panelWidth=(radius*HorizonCircumference)/HorizonPanelCount;
        glm::vec3 const bottom=forward*radius+glm::vec3(0,bottomHeight,0);
        return {bottom,bottom+glm::vec3(0,height,0),
                bottom+glm::vec3(forward.z,0,-forward.x)*panelWidth,phase};
    }
}
