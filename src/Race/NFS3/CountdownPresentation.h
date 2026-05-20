#pragma once

#include "RaceStart.h"
#include <array>
#include <cmath>
#include <span>

namespace OpenNFS::NFS3 {
    struct CountdownPresentation {
        bool visible{};
        int x{}, y{};
        float scale{}, depth{30.f};
        std::array<float, 9> rotation{};
    };

    // 00482620. Viewport coordinates are top-left based. Advances are from
    // test.gfx for the chosen text; GO is localization entry 0x150.
    [[nodiscard]] inline CountdownPresentation PresentCountdown(int tick, StartSignal signal,
        int viewportX, int viewportY, int width, int height, bool splitScreen, std::span<float const> advances) {
        CountdownPresentation result;
        if (tick <= 288 || tick >= 544 || signal >= StartSignal::None) return result;
        result.visible = true;
        float const viewportScale = static_cast<float>(width) * (1.f / 640.f);
        float angle;
        if (signal == StartSignal::Go) {
            result.scale = (static_cast<float>((tick - 512) & 7) * (1.f / 32.f) + 2.f) * viewportScale;
            angle = .05f;
        } else {
            float const phase = static_cast<float>((512 - tick) & 63) * (1.f / 32.f);
            result.scale = phase * viewportScale;
            angle = -phase * .5f;
        }
        if (splitScreen) result.scale *= .5f;
        int textWidth = 0;
        for (float advance : advances) textWidth = static_cast<int>(static_cast<float>(textWidth) + result.scale * advance);
        result.x = viewportX + width / 2 - textWidth / 2;
        result.y = static_cast<int>(static_cast<float>(viewportY + height / 2) -
                                    static_cast<float>(splitScreen ? 40 : 80) * viewportScale);
        // The original trigonometric helpers use turns and this double constant.
        constexpr double kOriginalRadiansPerTurn = 6.283184714;
        float const sine = static_cast<float>(std::sin(static_cast<double>(angle) * kOriginalRadiansPerTurn));
        float const cosine = static_cast<float>(std::cos(static_cast<double>(angle) * kOriginalRadiansPerTurn));
        result.rotation = {1.f, 0.f, 0.f, 0.f, cosine, sine, 0.f, -sine, cosine};
        return result;
    }
}
