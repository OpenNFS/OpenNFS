#pragma once
#include "UIElement.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace OpenNFS {
    // Normalized slider. Pointer capture is owned by UIManager, just like dropdowns.
    class UISlider final : public UIElement {
      public:
        UISlider(float scale, uint32_t layer, glm::vec2 location, std::string id)
            : UIElement(UIElementType::Slider, scale, layer, location, std::move(id)) {}

        bool Contains(glm::vec2 point) const {
            return visible && enabled && point.x >= location.x && point.x <= location.x + size.x * scale &&
                   point.y >= location.y && point.y <= location.y + size.y * scale;
        }
        void SetValue(float next, bool notify = false) {
            next = std::isfinite(next) ? std::clamp(next, 0.f, 1.f) : 0.f;
            if (value == next) return;
            value = next;
            if (notify) Activate();
        }
        void Update(glm::vec2 const &cursor, bool click) override {
            if (!visible || !enabled) { dragging = hovered = false; return; }
            hovered = Contains(cursor);
            if (click && hovered) dragging = true;
            if (dragging) SetValue((cursor.x - location.x) / (size.x * scale), true);
        }
        glm::vec2 size{200, 40};
        float value{}, textScale{1.f};
        bool focused{}, hovered{}, dragging{};
        std::string text, fontName{"default"};
        glm::vec4 colour{1.f}, accent{0.45f, 0.6f, 0.9f, 1.f}, hoverColour{1.f};
    };
}
