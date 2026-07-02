#pragma once

#include "../../Physics/Shared/OriginalFloat.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace OpenNFS::NFS4 {
    struct WheelEffectInput {
        float roadAlignment{1}, frontSlip{}, rearSlip{}, slipRatio{}, speed{};
        bool airborne{};
        // Replay/network cars use the recorded axle-effect flags instead of
        // their locally calculated slip. Keep that override explicit.
        int participantMode{}, remoteState{};
        bool remoteVehicle{};
        std::uint8_t recordedEffects{};
    };

    // 0044b9f0: effect strength at vehicle +9bc..+9c8. This is shared by
    // tire sound, particles and skid marks, not a new tire-force calculation.
    inline float WheelEffectStrength(WheelEffectInput const &input, unsigned wheel) {
        constexpr std::uint32_t MinimumAlignmentBits = 0x3f666666; // Original integer comparison includes this float.
        constexpr float SlipRatioThreshold = .15f;
        constexpr float SlipRatioMultiplier = 6.f;
        constexpr float EffectScale = .1f;
        constexpr float RecordedSpeedScale = .022369863465428352f;
        if (input.airborne || std::bit_cast<std::int32_t>(input.roadAlignment) < static_cast<std::int32_t>(MinimumAlignmentBits)) return 0;
        bool const front = wheel < 2;
        float const axleSlip = front ? ClassicPhysics::MultiplyOriginalConstant(input.frontSlip, 7.5) : input.rearSlip;
        float const lateralSlip = (std::abs(input.slipRatio) - SlipRatioThreshold) * SlipRatioMultiplier;
        float strength = std::clamp(std::max(axleSlip, lateralSlip) * EffectScale, 0.f, 1.f);
        if (input.participantMode > 1 && input.remoteVehicle && input.remoteState == 2) {
            unsigned const axleFlag = front ? 0x20 : 0x40;
            if (input.recordedEffects & axleFlag) {
                strength = std::clamp(input.speed * RecordedSpeedScale, 0.f, 1.f);
                if (!front && (input.recordedEffects & 0x10)) strength = std::min(1.f, strength * 2.5f);
            }
        }
        return strength;
    }

    enum class WheelMarkType : std::uint8_t { None, Rubber, Ground };

    struct WheelMarkAppearance {
        float strength{}, halfWidth{};
    };

    // 004497d0: strength is returned in ST(0), width through the pointer in
    // EBX. Both outputs are consumed by 0044aea0 and its stopping counterpart.
    inline WheelMarkAppearance CalculateWheelMarkAppearance(glm::vec3 velocity, glm::vec3 angularVelocity, glm::vec3 forward,
                                    glm::vec3 wheelDimensions, float speed, float effect, int steering, int axleState, bool front) {
        auto magnitude = [](glm::vec3 v) { return std::sqrt(v.z * v.z + v.x * v.x + v.y * v.y); };
        float const motion = magnitude(angularVelocity) + speed;
        float const length = magnitude(velocity);
        if (length != 0) velocity *= 1.f / length;
        if (front) {
            float const turns = ClassicPhysics::MultiplyOriginalConstant(static_cast<float>(steering), .08);
            float const radians = ClassicPhysics::MultiplyOriginalConstant(turns, 6.283184714);
            float const sine = static_cast<float>(std::sin(static_cast<double>(radians)));
            float const cosine = static_cast<float>(std::cos(static_cast<double>(radians)));
            forward = {forward.z * sine + forward.x * cosine, forward.y, forward.z * cosine - forward.x * sine};
        }
        float const alignment = velocity.x * forward.x + velocity.y * forward.y + velocity.z * forward.z;
        float const lateral = 1.f - std::abs(alignment);
        float const sidewaysWidth = ClassicPhysics::MultiplyOriginalConstant(lateral * wheelDimensions.z, .4);
        float const halfWidth = (1.f - lateral) * wheelDimensions.x + sidewaysWidth;
        float const baseline = std::abs(static_cast<float>(axleState)) * .2f + .2f;
        float const strength = motion * (1.f / 64.f) * lateral + baseline;
        // Match the original ordered selection, including effect > 1 inputs.
        return {effect > strength ? effect : std::min(strength, 1.f), halfWidth};
    }

    // 0044b820 / 005bfe10. The surface index is masked to four bits here,
    // independently of the other particle/sound fields in the surface table.
    inline WheelMarkType SelectWheelMark(float effect, unsigned surface, unsigned weather) {
        constexpr std::array<std::array<std::uint8_t, 16>, 3> Types{{
            {{0, 1, 0, 2, 1, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0}},
            {{0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
            {{0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}}
        }};
        if (effect == 0 || weather >= Types.size()) return WheelMarkType::None;
        return static_cast<WheelMarkType>(Types[weather][surface & 15]);
    }
}
