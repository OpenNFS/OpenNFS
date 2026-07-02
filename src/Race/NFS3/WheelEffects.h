#pragma once

#include "../../Physics/Shared/OriginalFloat.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>

namespace OpenNFS::NFS3 {
    // 004aaed1 clears +598 on both manual and automatic powertrain paths.
    constexpr int PlayerFrontAxleEffectState = 0;
    // 0042a560. NFS3 has no slip-ratio contribution or network override here.
    inline float WheelEffectStrength(float frontSkid, float rearSkid, unsigned wheel, bool airborne, float alignment) {
        if (airborne || double(alignment) < .9) return 0;
        float const skid = wheel < 2 ? ClassicPhysics::MultiplyOriginalConstant(frontSkid, 7.5) : rearSkid;
        return std::clamp(skid, 0.f, 10.f);
    }

    // 0042a480 / 00553090: only the dry table permits rubber marks. The
    // High Stakes ground material must not be inferred from NFS3 surface 3.
    inline bool EmitsWheelMark(float effect, unsigned surface, unsigned weather) {
        constexpr std::array<bool, 16> Dry{false, true, false, false, true, false, false, true,
                                          false, false, true, true, true, false, false, false};
        return effect != 0 && weather == 0 && Dry[surface & 15];
    }

    // 00429880. Unlike HS, this uses the unsteered forward vector, clamps to
    // 0..1 and does not take max(strength, wheelEffect). axleState is original
    // +598 for front wheels and +594 for rear wheels.
    inline float WheelMarkStrength(glm::vec3 velocity, glm::vec3 angularVelocity, glm::vec3 forward,
                                    float speed, int axleState) {
        auto magnitude = [](glm::vec3 v) { return std::sqrt(v.z * v.z + v.x * v.x + v.y * v.y); };
        float const motion = magnitude(angularVelocity) + speed;
        float const length = magnitude(velocity);
        if (length != 0) velocity *= 1.f / length;
        float const alignment = velocity.x * forward.x + velocity.y * forward.y + velocity.z * forward.z;
        float const baseline = std::abs(static_cast<float>(axleState)) * .2f + .2f;
        return std::clamp(motion * (1.f / 64.f) * (1.f - std::abs(alignment)) + baseline, 0.f, 1.f);
    }
}
