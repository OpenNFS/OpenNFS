#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace OpenNFS::HudGauges {
    // Small analog HUD gauges, recovered from 0x004d36d0 and 0x004d4980.
    // Coordinates are framebuffer pixels, with Y increasing downwards.
    struct GaugePoint { float x{}, y{}; };
    using GaugeNeedle = std::array<GaugePoint, 3>;

    enum class GaugeKind { Speedometer, Tachometer };

    inline GaugeNeedle HighStakesNeedle(GaugeKind kind, float reading,
                                       float left, float top, float right, float bottom) {
        constexpr float atlasFaceSize = 64.f;
        constexpr float radiansPerTurn = 6.2831854820251465f;
        constexpr float speedTurnsPerMetrePerSecond = .007456333376467228f;
        constexpr float tachometerTurnsPerRpm = .00008547008474124596f;
        constexpr float needleLength = 21.33333396911621f;
        constexpr float needleLengthMultiplier = 1.25f;
        constexpr float needleBaseWidth = 4.f;

        float const scale = (right - left) / atlasFaceSize;
        GaugePoint const centre{(right - left) * .5f + left, (bottom - top) * .5f + top};
        float const turns = kind == GaugeKind::Speedometer ?
            reading * speedTurnsPerMetrePerSecond + .25f : reading * tachometerTurnsPerRpm + .32f;
        float const angle = turns * radiansPerTurn;
        float const cosine = std::cos(angle), sine = std::sin(angle);
        // Perpendicular to the needle. The original uses a slope and square root;
        // this equivalent unit vector also remains finite on the horizontal axis.
        float const halfWidth = scale * needleBaseWidth * .5f;
        float const sideX = halfWidth * std::abs(sine);
        float const sideY = -halfWidth * std::copysign(1.f, sine) * cosine;
        float const tipLength = scale * needleLengthMultiplier * needleLength;
        float const tailX = cosine * needleLength * .5f, tailY = sine * needleLength * .5f;
        return {{{centre.x + tipLength * cosine, centre.y + tipLength * sine},
                 {(centre.x + sideX) - tailX, (centre.y + sideY) - tailY},
                 {(centre.x - sideX) - tailX, (centre.y - sideY) - tailY}}};
    }

    // NFS3 0x0048a220 / 0x00489e00. Its needles end at the hub, without the
    // High Stakes tail, and its tachometer uses a different angular scale.
    inline GaugeNeedle HotPursuitNeedle(GaugeKind kind, float reading,
                                       float left, float top, float right, float bottom) {
        constexpr float speedTurnsPerMetrePerSecond = .007456333376467228f;
        constexpr float tachometerTurnsPerRpm = .00010101010411744937f;
        constexpr double radiansPerTurn = 6.283184714; // Original double constant.
        float const scale = (right - left) / 64.f;
        GaugePoint const centre{(left + right) * .5f, (top + bottom) * .5f};
        float const turns = kind == GaugeKind::Speedometer ?
            reading * speedTurnsPerMetrePerSecond + .25f : reading * tachometerTurnsPerRpm + .3f;
        float const angle = static_cast<float>(turns * radiansPerTurn);
        float const cosine = std::cos(angle), sine = std::sin(angle);
        float const length = scale * 21.33333396911621f;
        float const halfWidth = scale * 2.f;
        float const sideX = halfWidth * std::abs(sine);
        float const sideY = -halfWidth * std::copysign(1.f, sine) * cosine;
        return {{{centre.x + length * cosine, centre.y + length * sine},
                 {centre.x + sideX, centre.y + sideY}, {centre.x - sideX, centre.y - sideY}}};
    }

    // NFS4 0x004ceb30 / NFS3 0x0047f340 choose the texture's red band.
    // Return the numeric prefix of the 400H/L/B ... 900H/L/B texture name.
    inline int TachometerFace(int redlineRpm) {
        int const markedRedline = static_cast<int>((int64_t(std::clamp(redlineRpm, 0, 20000)) * 5) / 6);
        int const step = std::clamp((markedRedline - 3751) / 500, 0, 10);
        return 400 + step * 50;
    }
}
