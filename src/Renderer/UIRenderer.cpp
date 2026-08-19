#include "UIRenderer.h"

#include "../UI/UIButton.h"
#include "../UI/UIDropdown.h"
#include "../UI/UIImage.h"
#include "../UI/UIShape.h"
#include "../UI/UISlider.h"
#include "../UI/UITextField.h"

#include <algorithm>
#include <cmath>
#include <freetype/freetype.h>
#include <glm/gtc/matrix_transform.hpp>

namespace OpenNFS {
    UIRenderer::UIRenderer(std::map<std::string, UIFontAtlas> const &atlases) : m_fontAtlases(atlases) {
        // Configure VAO/VBO for menu texture quads
        glGenVertexArrays(1, &m_menuQuadVAO);
        glGenBuffers(1, &m_menuQuadVBO);
        glBindVertexArray(m_menuQuadVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_menuQuadVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(GLfloat) * 6 * 4, nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), nullptr);

        // Reset state
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);

        // Configure VAO/VBO for shape primitives (variable vertex counts so dynamic)
        glGenVertexArrays(1, &m_shapeVAO);
        glGenBuffers(1, &m_shapeVBO);
        glBindVertexArray(m_shapeVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_shapeVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(GLfloat) * 4 * 3 * 64, nullptr, GL_DYNAMIC_DRAW); // pre-alloc for up to 64 triangles
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), nullptr);

        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);
    }

    UIRenderer::~UIRenderer() {
        m_fontShader.cleanup();
        m_uiShader.cleanup();
        m_uiShapeShader.cleanup();
        glDeleteVertexArrays(1, &m_menuQuadVAO);
        glDeleteBuffers(1, &m_menuQuadVBO);
        glDeleteVertexArrays(1, &m_shapeVAO);
        glDeleteBuffers(1, &m_shapeVBO);
    }

    void UIRenderer::BeginRenderPass() {
        m_projectionMatrix = glm::ortho(0.0f, static_cast<float>(Config::get().resX), 0.0f, static_cast<float>(Config::get().resY));
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // Allow for hot reload of shaders
        m_uiShader.HotReload();
        m_fontShader.HotReload();
    }

    void UIRenderer::EndRenderPass() {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }

    void UIRenderer::RenderSlider(UISlider const *slider) const {
        auto const accent = slider->hovered || slider->focused || slider->dragging ? slider->hoverColour : slider->accent;
        auto const label = slider->text + ": " + std::to_string(static_cast<int>(std::lround(slider->value * 100))) + "%";
        RenderText(label, slider->fontName, slider->layer, slider->location.x,
                   slider->location.y + slider->size.y * slider->scale, slider->scale * slider->textScale,
                   slider->colour, true);
        auto const origin = slider->location + glm::vec2(0, 6 * slider->scale);
        UIShape const rail(ShapeType::Rectangle, {0.16f, 0.19f, 0.25f, 1.f}, slider->size.x, 3,
                           slider->scale, slider->layer, origin);
        UIShape const fill(ShapeType::Rectangle, accent, slider->size.x * slider->value, 3,
                           slider->scale, slider->layer, origin);
        UIShape const thumb(ShapeType::Rectangle, accent, 6, 13, slider->scale, slider->layer,
                            origin + glm::vec2((slider->size.x * slider->value - 3) * slider->scale, -5 * slider->scale));
        RenderShape(&rail);
        RenderShape(&fill);
        RenderShape(&thumb);
    }

    void UIRenderer::RenderButton(UIButton const *button) const {
        auto const &resource = (button->hovered || button->focused) && button->hoverResource && button->enabled
                                   ? *button->hoverResource : button->resource;
        UIShape const background(ShapeType::Rectangle, button->backgroundColour, button->size.x, button->size.y,
                                 button->scale, button->layer, button->location);
        if (button->backgroundColour.a > 0 && (button->focused || button->hovered || button->selected) && button->enabled) {
            glm::vec4 const border = button->selected ? glm::vec4(0.95f) : button->textHoverColour;
            UIShape const outline(ShapeType::Rectangle, border, button->size.x + 4, button->size.y + 4,
                                  button->scale, button->layer, button->location - glm::vec2(2 * button->scale));
            RenderShape(&outline);
        }
        if (button->backgroundColour.a > 0) RenderShape(&background);
        if (resource.textureID) RenderResource(resource, static_cast<GLint>(button->layer), button->location.x, button->location.y,
                       button->size.x, button->size.y, button->scale);
        RenderText(button->text, button->fontName, static_cast<GLint>(button->layer), button->location.x + button->textOffset.x,
                   button->location.y + button->textOffset.y, button->scale * button->textScale, button->textColour, true);
    }

    void UIRenderer::RenderDropdown(UIDropdown const *dropdown) const {
        if (!dropdown->isVisible) return;
        auto const &resource = dropdown->enabled && (dropdown->hovered || dropdown->focused || dropdown->isOpened) && dropdown->hoverResource
                                   ? *dropdown->hoverResource : dropdown->resource;
        if (resource.textureID) RenderResource(resource, dropdown->layer, dropdown->location.x, dropdown->location.y,
                       dropdown->size.x, dropdown->size.y, dropdown->scale);
        auto const colour = dropdown->enabled ? dropdown->textColour : glm::vec4(0.35f, 0.38f, 0.48f, 1);
        auto const label = dropdown->selectedEntry >= 0 && dropdown->selectedEntry < static_cast<int>(dropdown->entries.size())
                               ? dropdown->entries[dropdown->selectedEntry] : dropdown->text;
        RenderText(label, dropdown->fontName, dropdown->layer, dropdown->location.x + dropdown->textOffset.x,
                   dropdown->location.y + dropdown->textOffset.y, dropdown->scale * dropdown->textScale, colour, true);
        if (dropdown->showArrow) RenderText(">", dropdown->fontName, dropdown->layer,
                   dropdown->location.x + (dropdown->size.x - 22) * dropdown->scale,
                   dropdown->location.y + dropdown->textOffset.y, dropdown->scale * dropdown->textScale, colour, true);
    }

    void UIRenderer::RenderDropdownPopup(UIDropdown const *dropdown) const {
        if (!dropdown->isOpened || !dropdown->enabled || !dropdown->isVisible) return;
        if (dropdown->popupBorderColour.a > 0) {
            UIShape const border(ShapeType::Rectangle, dropdown->popupBorderColour, dropdown->entryWidth + 2,
                                 dropdown->entryHeight * dropdown->visibleRows + 2, dropdown->scale, 0,
                                 dropdown->popupLocation - glm::vec2(dropdown->scale));
            RenderShape(&border);
        }
        UIShape const panel(ShapeType::Rectangle, dropdown->popupColour, dropdown->entryWidth,
                            dropdown->entryHeight * dropdown->visibleRows, dropdown->scale, 0, dropdown->popupLocation);
        RenderShape(&panel);
        for (int row = 0; row < dropdown->visibleRows; ++row) {
            int const index = dropdown->firstVisible + row;
            auto const position = dropdown->EntryLocation(index);
            if (index == dropdown->highlighted && dropdown->popupHighlightColour.a > 0) {
                UIShape const highlight(ShapeType::Rectangle, dropdown->popupHighlightColour, dropdown->entryWidth,
                                        dropdown->entryHeight, dropdown->scale, 0, position);
                RenderShape(&highlight);
            }
            auto const colour = index == dropdown->highlighted ? dropdown->textHoverColour : dropdown->originalTextColour;
            RenderText(dropdown->entries[index], dropdown->fontName, 0, position.x + dropdown->textOffset.x,
                       position.y + dropdown->textOffset.y, dropdown->scale * dropdown->textScale, colour, true);
        }
        if (dropdown->visibleRows < static_cast<int>(dropdown->entries.size()) && dropdown->popupBorderColour.a > 0) {
            float const height = dropdown->entryHeight * dropdown->visibleRows;
            float const thumbHeight = height * dropdown->visibleRows / dropdown->entries.size();
            float const offset = (height - thumbHeight) * dropdown->firstVisible /
                                 (dropdown->entries.size() - dropdown->visibleRows);
            UIShape const thumb(ShapeType::Rectangle, dropdown->popupBorderColour, 3, thumbHeight,
                                dropdown->scale, 0, dropdown->popupLocation +
                                glm::vec2((dropdown->entryWidth - 4) * dropdown->scale, (height - thumbHeight - offset) * dropdown->scale));
            RenderShape(&thumb);
        }
    }

    void UIRenderer::RenderTextField(UITextField const *textField) const {
        RenderText(textField->text, textField->fontName, static_cast<GLint>(textField->layer), textField->location.x, textField->location.y,
                   textField->scale, textField->textColour, false);
    }

    void UIRenderer::RenderImage(UIImage const *image) const {
        if (!image->resource.textureID) return;
        float const width = image->size.x > 0 ? image->size.x : image->resource.width;
        float const height = image->size.y > 0 ? image->size.y : image->resource.height;
        glm::vec4 uv(0, 0, 1, 1);
        if (image->cover && width > 0 && height > 0) {
            float const sourceAspect = float(image->resource.width) / image->resource.height;
            float const targetAspect = width / height;
            if (sourceAspect > targetAspect) {
                float const crop = targetAspect / sourceAspect;
                uv.x = (1 - crop) / 2; uv.z = 1 - uv.x;
            } else {
                float const crop = sourceAspect / targetAspect;
                uv.y = (1 - crop) / 2; uv.w = 1 - uv.y;
            }
        }
        RenderResource(image->resource, static_cast<GLint>(image->layer), image->location.x, image->location.y,
                       width, height, image->scale, uv);
    }

    void UIRenderer::RenderShape(UIShape const *shape) const {
        CHECK_F(shape->layer <= 200, "Layer: %d is outside of range 0-200", shape->layer);

        float const x = shape->location.x;
        float const y = shape->location.y;
        float const w = shape->width * shape->scale;
        float const h = shape->height * shape->scale;

        std::vector<GLfloat> vertices;

        switch (shape->shapeType) {
        case ShapeType::Graph: {
            auto segment = [&](glm::vec2 a, glm::vec2 b) {
                glm::vec2 const delta = b - a;
                if (glm::dot(delta, delta) == 0.f) return;
                glm::vec2 const side = glm::normalize(glm::vec2(-delta.y, delta.x)) * shape->scale;
                for (auto const point : {a + side, a - side, b - side, a + side, b - side, b + side})
                    vertices.insert(vertices.end(), {point.x, point.y, 0.f, 0.f});
            };
            segment({x, y}, {x + w, y});
            segment({x, y}, {x, y + h});
            for (size_t i = 1; i < shape->samples.size(); ++i) {
                float const previous = shape->samples[i - 1], current = shape->samples[i];
                if (!std::isfinite(previous) || !std::isfinite(current)) continue;
                float const step = w / float(shape->samples.size() - 1);
                segment({x + float(i - 1) * step, y + std::clamp(previous, 0.f, 1.f) * h},
                        {x + float(i) * step, y + std::clamp(current, 0.f, 1.f) * h});
            }
            break;
        }
        case ShapeType::Rectangle:
            vertices = {
                x,     y + h, 0.f, 1.f,
                x,     y,     0.f, 0.f,
                x + w, y,     1.f, 0.f,
                x,     y + h, 0.f, 1.f,
                x + w, y,     1.f, 0.f,
                x + w, y + h, 1.f, 1.f,
            };
            break;

        case ShapeType::Triangle: {
            // Isosceles triangle: apex at top-center, base at bottom
            float const cx = x + w * 0.5f;
            vertices = {
                cx,    y + h, 0.f, 0.f, // apex
                x,     y,     0.f, 0.f, // bottom-left
                x + w, y,     0.f, 0.f, // bottom-right
            };
            break;
        }

        case ShapeType::Circle: {
            // Triangle fan: width is treated as the diameter, height is ignored
            float const cx = x + w * 0.5f;
            float const cy = y + w * 0.5f;
            float const r  = w * 0.5f;
            constexpr int segments  = 36;
            vertices.reserve(segments * 3 * 4);
            for (int i = 0; i < segments; ++i) {
                float const a0 = static_cast<float>(i) / segments * glm::two_pi<float>();
                float const a1 = static_cast<float>(i + 1) / segments * glm::two_pi<float>();
                // center
                vertices.insert(vertices.end(), {cx, cy, 0.f, 0.f});
                // edge vertex 0
                vertices.insert(vertices.end(), {cx + r * std::cos(a0), cy + r * std::sin(a0), 0.f, 0.f});
                // edge vertex 1
                vertices.insert(vertices.end(), {cx + r * std::cos(a1), cy + r * std::sin(a1), 0.f, 0.f});
            }
            break;
        }
        }

        m_uiShapeShader.use();
        m_uiShapeShader.loadLayer(static_cast<GLint>(shape->layer));
        m_uiShapeShader.loadColour(shape->colour);
        m_uiShapeShader.loadFill(shape->fill);
        m_uiShapeShader.loadProjectionMatrix(m_projectionMatrix);

        glBindVertexArray(m_shapeVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_shapeVBO);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(GLfloat)), vertices.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 4));
        glBindVertexArray(0);

        m_uiShapeShader.unbind();
    }

    void UIRenderer::RenderText(std::string const &text, std::string const &fontName, GLint const layer, GLfloat x, GLfloat const y,
                                GLfloat scale, glm::vec4 const colour, bool isButtonText) const {
        CHECK_F(layer >= 0 && layer <= 200, "Layer: %d is outside of range 0-200", layer);

        // Get the font atlas
        auto const it = m_fontAtlases.find(fontName);
        if (it == m_fontAtlases.end()) {
            LOG(WARNING) << "Font not found: " << fontName << ", skipping text render";
            return;
        }
        UIFontAtlas const &atlas = it->second;
        scale *= atlas.GetScale();

        // Activate the corresponding render state
        m_fontShader.use();
        m_fontShader.loadLayer(layer, isButtonText);
        m_fontShader.loadColour(colour);
        m_fontShader.loadProjectionMatrix(m_projectionMatrix);

        // Bind the atlas texture once
        m_fontShader.loadGlyphTexture(atlas.GetTextureID());

        glBindVertexArray(atlas.GetVAO());
        // Iterate through all characters

        for (int i = 0; i < text.length(); ++i) {
            // Calculate the code point of the current character
            uint32_t ch_idx = 0;
            if ((text[i] & 128)) {
                if ((text[i] & 64) && (text[i] & 32) && (text[i] & 16)) {
                    ch_idx = ((uint32_t)(text[i] & 0x0E)) << 18;
                    ch_idx += ((uint32_t)(text[i+1] & 0x3F)) << 12;
                    ch_idx += ((uint32_t)(text[i+2] & 0x3F)) << 6;
                    ch_idx += (uint32_t)(text[i+3] & 0x3F);
                    i += 3;
                } else if ((text[i] & 64) && (text[i] & 32)) {
                    ch_idx = ((uint32_t)(text[i] & 0x0F)) << 12;
                    ch_idx += ((uint32_t)(text[i+1] & 0x3F)) << 6;
                    ch_idx += (uint32_t)(text[i+2] & 0x3F);
                    i += 2;
                } else if ((text[i] & 64)) {
                    ch_idx = ((uint32_t)(text[i] & 0x1F)) << 6;
                    ch_idx += (uint32_t)(text[i+1] & 0x3F);
                    i += 1;
                } else {
                    // This is invalid
                    continue;
                }
            } else {
                // This is just an ascii character
                ch_idx = (uint32_t) text[i];
            }

            auto const &ch = atlas.GetCharacter(ch_idx);

            // Skip glyphs with no pixels
            if (ch.bw == 0 || ch.bh == 0) {
                x += ch.ax * scale;
                continue;
            }

            GLfloat const xpos = x + ch.bl * scale;
            GLfloat const ypos = y - (ch.bh - ch.bt) * scale;
            GLfloat const w = ch.bw * scale;
            GLfloat const h = ch.bh * scale;

            // Calculate texture coordinates from atlas
            GLfloat const tx = ch.tx;
            GLfloat const ty = ch.ty;
            GLfloat const tx2 = tx + ch.bw / static_cast<float>(atlas.GetWidth());
            GLfloat const ty2 = ty + ch.bh / static_cast<float>(atlas.GetHeight());

            // Update VBO for each character with atlas texture coordinates
            GLfloat const vertices[6][4] = {{xpos, ypos + h, tx, ty}, {xpos, ypos, tx, ty2},      {xpos + w, ypos, tx2, ty2},
                                            {xpos, ypos + h, tx, ty}, {xpos + w, ypos, tx2, ty2}, {xpos + w, ypos + h, tx2, ty}};

            // Update content of VBO memory
            glBindBuffer(GL_ARRAY_BUFFER, atlas.GetVBO());
            glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            // Render quad
            glDrawArrays(GL_TRIANGLES, 0, 6);
            // Advance cursor for the next glyph
            x += ch.ax * scale;
        }
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);

        m_fontShader.unbind();
    }

    void UIRenderer::RenderResource(UIResource const &resource, GLint const layer, GLfloat const x, GLfloat const y,
                                    GLfloat const scale) const {
        // TODO: Actually implement this rescaling scaling properly
        constexpr float ratioX = 1.0f; // (float) resource.width / Config::get().resX;
        constexpr float ratioY = 1.0f; // (float) resource.height / Config::get().resY;

        RenderResource(resource, layer, x, y, ratioX * resource.width, ratioY * resource.height, scale);
    }

    void UIRenderer::RenderResource(UIResource const &resource, GLint const layer, GLfloat const x, GLfloat const y, GLfloat const width,
                                    GLfloat const height, GLfloat const scale, glm::vec4 const uv) const {
        CHECK_F(layer >= 0 && layer <= 200, "Layer: %d is outside of range 0-200", layer);

        GLfloat const xpos{x};
        GLfloat const ypos{y};
        // Iterate through all characters
        GLfloat const w{width * scale};
        GLfloat const h{height * scale};
        // Update VBO
        GLfloat const vertices[6][4]{{xpos, ypos + h, uv.x, uv.y}, {xpos, ypos, uv.x, uv.w}, {xpos + w, ypos, uv.z, uv.w},
                                     {xpos, ypos + h, uv.x, uv.y}, {xpos + w, ypos, uv.z, uv.w}, {xpos + w, ypos + h, uv.z, uv.y}};

        // Activate the corresponding render state
        m_uiShader.use();
        m_uiShader.loadLayer(layer);
        m_uiShader.loadColour(glm::vec3(1, 1, 1));
        m_uiShader.loadProjectionMatrix(m_projectionMatrix);
        // Render menu texture over quad
        m_uiShader.loadUITexture(resource.textureID);

        glBindVertexArray(m_menuQuadVAO);
        // Update content of VBO memory
        glBindBuffer(GL_ARRAY_BUFFER, m_menuQuadVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        // Render quad
        glDrawArrays(GL_TRIANGLES, 0, 6);
        // Reset state
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);

        m_uiShader.unbind();
    }
} // namespace OpenNFS
