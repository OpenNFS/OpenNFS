#pragma once

#include "UIElement.h"
#include <vector>

namespace OpenNFS {
    enum class ShapeType { Rectangle, Circle, Triangle, Graph };

    class UIShape final : public UIElement {
      public:
        UIShape(ShapeType _shapeType, glm::vec4 const &_colour, float _width, float _height, float _scale, uint32_t _layer,
                glm::vec2 const &_location, std::string id = "");
        void Update(glm::vec2 const &cursorPosition, bool click) override;

        ShapeType shapeType;
        glm::vec4 colour;
        // 0: solid, 1: horizontal fade, 2: glow, 3/4: vertical fades.
        int fill{0};
        float width;
        float height;
        // Equally spaced samples normalized to [0, 1].
        std::vector<float> samples;
    };
} // namespace OpenNFS
