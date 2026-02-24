#include "UIButton.h"

namespace OpenNFS {
    UIButton::UIButton(UIResource const &_resource, std::string const &_text, glm::vec4 const &_textColour, glm::vec4 const &_hoverColour,
                       float const _scale, uint32_t const _layer, glm::vec2 const &_location, glm::vec2 const &_textOffset, std::string id,
                       std::string const &_fontName)
        : UIElement(UIElementType::Button, _scale, _layer, _location, id), resource(_resource), text(_text), textColour(_textColour),
          originalTextColour(_textColour), textHoverColour(_hoverColour), textOffset(_textOffset), fontName(_fontName), size(_resource.width, _resource.height) {
    }

    bool UIButton::Contains(glm::vec2 const &point) const {
        return visible && enabled && point.x >= location.x && point.x <= location.x + size.x * scale &&
               point.y >= location.y && point.y <= location.y + size.y * scale;
    }

    void UIButton::Update(glm::vec2 const &cursorPosition, bool const click) {
        hovered = Contains(cursorPosition);
        textColour = !enabled ? glm::vec4(0.35f, 0.38f, 0.48f, 1.0f) :
                     (hovered || focused ? textHoverColour : originalTextColour);
        if (hovered) {
            if (click) Activate();
            else onHoverFunction();
        }
    }
} // namespace OpenNFS
