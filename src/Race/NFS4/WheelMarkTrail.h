#pragma once

#include "SkidMarks.h"
#include "WheelEffects.h"

namespace OpenNFS::NFS4 {
    // Contact/material state outside the geometric sampler: vehicle +9cc
    // and +9d0, maintained by 0044aea0 / 0044ada0 / 0044bb90.
    struct WheelMarkTrail {
        SkidMarks::WheelTrail trail;
        WheelMarkType previousType{WheelMarkType::None};
        glm::vec3 lastContact{};

        std::optional<SkidMarks::Quad> Update(std::int32_t tick, bool enabled, bool hasContact,
            glm::vec3 position, glm::vec3 normal, WheelMarkType type, WheelMarkAppearance appearance) {
            if (!enabled) {
                trail.Break();
                previousType = WheelMarkType::None;
                return std::nullopt;
            }
            if (type == WheelMarkType::None) {
                std::optional<SkidMarks::Quad> result;
                if (previousType != WheelMarkType::None && hasContact) {
                    // Original stopping path uses the last supplied contact,
                    // not the current wheel position. Its material is rubber
                    // even when terminating a ground trail.
                    result = trail.Sample(tick, lastContact, normal, appearance.strength,
                        appearance.halfWidth, SkidMarks::Material::Rubber, true);
                }
                previousType = WheelMarkType::None;
                return result;
            }
            if (previousType != WheelMarkType::None && previousType != type) trail.Break();
            if (!hasContact) {
                trail.Break();
                previousType = WheelMarkType::None;
                return std::nullopt;
            }
            if (type == WheelMarkType::Ground) {
                appearance.halfWidth *= 2.25f;
                appearance.strength = 1;
            }
            auto result = trail.Sample(tick, position, normal, appearance.strength, appearance.halfWidth,
                type == WheelMarkType::Ground ? SkidMarks::Material::Ground : SkidMarks::Material::Rubber);
            lastContact = position;
            previousType = type;
            return result;
        }
    };
}
