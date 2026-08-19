#include "UILayoutLoader.h"

#include <algorithm>
#include <fstream>
#include <filesystem>
#include <regex>
#include <sstream>

#include <json/json.hpp>

#include "../Config.h"
#include "UIButton.h"
#include "UIDropdown.h"
#include "UIImage.h"
#include "UIShape.h"
#include "UISlider.h"
#include "UITextField.h"

using json = nlohmann::json;

namespace OpenNFS {
    UILayoutLoader::UILayoutLoader(std::map<std::string, UIResource> const &resourceMap, std::map<std::string, UIFont> const &fontMap)
        : m_resourceMap(resourceMap), m_fontMap(fontMap) {
        // Register built-in variables
        RegisterVariable("ONFS_VERSION", ONFS_VERSION);
        RegisterVariable("resX", std::to_string(Config::get().resX));
        RegisterVariable("resY", std::to_string(Config::get().resY));
    }

    void UILayoutLoader::RegisterVariable(std::string const &name, std::string const &value) {
        m_variables[name] = value;
    }

    std::string UILayoutLoader::ProcessTextTemplate(std::string const &templateStr) const {
        std::string result = templateStr;
        std::regex varPattern(R"(\{([a-zA-Z_][a-zA-Z0-9_]*)\})");
        std::smatch match;

        size_t searchPos = 0;
        while (searchPos < result.length()) {
            std::string searchStr = result.substr(searchPos);
            if (std::regex_search(searchStr, match, varPattern)) {
                std::string const varName = match[1].str();
                auto const it = m_variables.find(varName);

                if (it != m_variables.end()) {
                    size_t const matchPos = searchPos + match.position(0);
                    result.replace(matchPos, match.length(0), it->second);
                    searchPos = matchPos + it->second.length();
                } else {
                    // Skip this match and continue searching
                    searchPos = searchPos + match.position(0) + match.length(0);
                }
            } else {
                break;
            }
        }

        return result;
    }

    float UILayoutLoader::EvaluateExpression(std::string const &expr) const {
        // First, process any variable templates
        std::string processed = ProcessTextTemplate(expr);

        // Remove whitespace
        processed.erase(std::remove_if(processed.begin(), processed.end(), ::isspace), processed.end());

        // Simple expression evaluator supporting +, -, *, /
        std::regex exprPattern(R"((-?\d+\.?\d*)\s*([+\-*/])\s*(-?\d+\.?\d*))");
        std::smatch match;

        while (std::regex_search(processed, match, exprPattern)) {
            float const left = std::stof(match[1].str());
            char const op = match[2].str()[0];
            float const right = std::stof(match[3].str());

            float result = 0.0f;
            switch (op) {
            case '+':
                result = left + right;
                break;
            case '-':
                result = left - right;
                break;
            case '*':
                result = left * right;
                break;
            case '/':
                result = right != 0.0f ? left / right : 0.0f;
                break;
            }

            processed = std::regex_replace(processed, exprPattern, std::to_string(result), std::regex_constants::format_first_only);
        }

        // If no operators found, just parse as a number
        try {
            return std::stof(processed);
        } catch (...) {
            LOG(WARNING) << "Failed to evaluate expression: " << expr;
            return 0.0f;
        }
    }

    glm::vec4 UILayoutLoader::ParseColour(std::string const &hexColour) {
        std::string hex = hexColour;
        if (!hex.empty() && hex[0] == '#') {
            hex = hex.substr(1);
        }

        // Default to opaque white if parsing fails
        if (hex.length() != 6 && hex.length() != 8) {
            LOG(WARNING) << "Invalid colour format: " << hexColour;
            return glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
        }

        auto const r = static_cast<float>(std::stoi(hex.substr(0, 2), nullptr, 16)) / 255.0f;
        auto const g = static_cast<float>(std::stoi(hex.substr(2, 2), nullptr, 16)) / 255.0f;
        auto const b = static_cast<float>(std::stoi(hex.substr(4, 2), nullptr, 16)) / 255.0f;
        auto const a = hex.length() == 8 ? static_cast<float>(std::stoi(hex.substr(6, 2), nullptr, 16)) / 255.0f : 1.0f;

        return glm::vec4(r, g, b, a);
    }

    std::vector<std::shared_ptr<UIElement>> UILayoutLoader::LoadLayout(std::string const &jsonPath,
                                                                       CallbackRegistry const &callbacks) const {
        std::vector<std::shared_ptr<UIElement>> elements;

        std::ifstream file(jsonPath);
        if (!file.is_open()) {
            LOG(WARNING) << "Failed to open UI layout file: " << jsonPath;
            return elements;
        }

        float scaleFactorX = static_cast<float>(Config::get().resX) / static_cast<float>(DEFAULT_X_RESOLUTION);
        float scaleFactorY = static_cast<float>(Config::get().resY) / static_cast<float>(DEFAULT_Y_RESOLUTION);

        try {
            json layoutJson = json::parse(file);
            // A shared document supplies the canvas, styles and background elements.
            if (layoutJson.contains("extends")) {
                auto basePath = std::filesystem::path(jsonPath).parent_path() / layoutJson["extends"].get<std::string>();
                std::ifstream baseFile(basePath);
                json base = json::parse(baseFile);
                auto elements = base.value("elements", json::array());
                for (auto const &entry : layoutJson.value("elements", json::array())) {
                    auto existing = std::find_if(elements.begin(), elements.end(), [&](auto const &item) {
                        return entry.contains("id") && item.value("id", "") == entry["id"].get<std::string>();
                    });
                    if (existing == elements.end()) elements.push_back(entry);
                    else existing->update(entry);
                }
                base.update(layoutJson);
                base["elements"] = std::move(elements);
                layoutJson = std::move(base);
            }
            glm::vec2 offset(0.0f);
            float canvasWidth = DEFAULT_X_RESOLUTION, canvasHeight = DEFAULT_Y_RESOLUTION;
            bool const hasCanvas = layoutJson.contains("canvas");
            if (hasCanvas) {
                float const width = layoutJson["canvas"].at("width");
                float const height = layoutJson["canvas"].at("height");
                if (width <= 0 || height <= 0) throw std::runtime_error("Invalid UI canvas size");
                bool const expand = layoutJson["canvas"].value("mode", "fit") == "expand";
                float const minWidth = layoutJson["canvas"].value("minWidth", width);
                if (minWidth <= 0) throw std::runtime_error("Invalid UI minimum width");
                float const fit = std::min(Config::get().resX / (expand ? minWidth : width), Config::get().resY / height);
                scaleFactorX = scaleFactorY = fit;
                canvasWidth = expand ? Config::get().resX / fit : width;
                canvasHeight = expand ? Config::get().resY / fit : height;
                offset = {(Config::get().resX - canvasWidth * fit) / 2, (Config::get().resY - canvasHeight * fit) / 2};
            }

            if (!layoutJson.contains("elements") || !layoutJson["elements"].is_array()) {
                LOG(WARNING) << "Invalid layout JSON: missing 'elements' array";
                return elements;
            }

            for (auto elemJson : layoutJson["elements"]) {
                try {
                    if (elemJson.contains("style")) {
                        json styled = layoutJson.at("styles").at(elemJson["style"].get<std::string>());
                        styled.update(elemJson);
                        elemJson = std::move(styled);
                    }
                    std::string const type = elemJson.value("type", "");
                    float scale = elemJson.value("scale", 1.0f);
                    auto const layer = elemJson.value("layer", 0u);
                    std::string const id = elemJson.value("id", "");

                    // Parse position
                    glm::vec2 position(0.0f, 0.0f);
                    if (elemJson.contains("position")) {
                        auto const &posJson = elemJson["position"];
                        if (posJson.contains("x")) {
                            std::string const xStr =
                                posJson["x"].is_string() ? posJson["x"].get<std::string>() : std::to_string(posJson["x"].get<float>());
                            position.x = EvaluateExpression(xStr);
                        }
                        if (posJson.contains("y")) {
                            std::string const yStr =
                                posJson["y"].is_string() ? posJson["y"].get<std::string>() : std::to_string(posJson["y"].get<float>());
                            position.y = EvaluateExpression(yStr);
                        }
                    }

                    if (elemJson.contains("anchor")) {
                        position.x += elemJson["anchor"].value("x", 0.0f) * canvasWidth;
                        position.y += elemJson["anchor"].value("y", 0.0f) * canvasHeight;
                    }
                    auto dimension = [&](char const *key, char const *edge, float fallback, float extent, float origin) {
                        return elemJson.contains(edge) ? std::max(0.0f, extent - origin - elemJson[edge].get<float>())
                                                      : elemJson.value(key, fallback);
                    };
                    float const width = dimension("width", "right", 0.0f, canvasWidth, position.x);
                    float const height = dimension("height", "top", 0.0f, canvasHeight, position.y);

                    glm::vec2 textOffset(0.0f, 0.0f);
                    if (elemJson.contains("textOffset")) {
                        auto const &ofsJson = elemJson["textOffset"];
                        if (ofsJson.contains("x")) {
                            std::string const xStr =
                                ofsJson["x"].is_string() ? ofsJson["x"].get<std::string>() : std::to_string(ofsJson["x"].get<float>());
                            textOffset.x = EvaluateExpression(xStr);
                        }
                        if (ofsJson.contains("y")) {
                            std::string const yStr =
                                ofsJson["y"].is_string() ? ofsJson["y"].get<std::string>() : std::to_string(ofsJson["y"].get<float>());
                            textOffset.y = EvaluateExpression(yStr);
                        }
                    }

                    // Scale the position based on screen resolution
                    scale *= std::min(scaleFactorX, scaleFactorY);
                    position.x *= scaleFactorX;
                    position.y *= scaleFactorY;
                    position += offset;
                    textOffset.x *= scaleFactorX;
                    textOffset.y *= scaleFactorY;

                    // Create element based on type
                    std::unique_ptr<UIElement> element;

                    if (type == "image") {
                        std::string const resourceName = elemJson.value("resource", "");
                        auto const it = m_resourceMap.find(resourceName);
                        if (it != m_resourceMap.end()) {
                            element = std::make_unique<UIImage>(it->second, scale, layer, position, id);
                        } else {
                            LOG(WARNING) << "Resource not found: " << resourceName;
                            continue;
                        }
                    } else if (type == "textfield") {
                        std::string const textTemplate = elemJson.value("text", "");
                        std::string const text = ProcessTextTemplate(textTemplate);
                        std::string const colourStr = elemJson.value("colour", "#FFFFFF");
                        glm::vec4 const colour = ParseColour(colourStr);
                        std::string const font = elemJson.value("font", "default");

                        element = std::make_unique<UITextField>(text, colour, scale, layer, position, id, font);
                    } else if (type == "slider") {
                        auto slider = std::make_unique<UISlider>(scale, layer, position, id);
                        slider->size = {std::max(1.f, width), std::max(1.f, height)};
                        slider->text = elemJson.value("text", "");
                        slider->fontName = elemJson.value("font", "default");
                        slider->textScale = elemJson.value("textScale", 1.f);
                        slider->colour = ParseColour(elemJson.value("colour", "#FFFFFF"));
                        slider->accent = ParseColour(elemJson.value("accent", "#729BE5"));
                        slider->hoverColour = ParseColour(elemJson.value("hoverColour", "#FFFFFF"));
                        slider->SetValue(elemJson.value("value", 0.f));
                        element = std::move(slider);
                    } else if (type == "button") {
                        std::string const resourceName = elemJson.value("resource", "missingResource");
                        auto const it = m_resourceMap.find(resourceName);
                        if (it == m_resourceMap.end()) throw std::runtime_error("Missing button resource: " + resourceName);
                        std::string const textTemplate = elemJson.value("text", "<No Text>");
                        std::string const text = ProcessTextTemplate(textTemplate);
                        std::string const colourStr = elemJson.value("colour", "#FFFFFF");
                        glm::vec4 const colour = ParseColour(colourStr);
                        std::string const hoverColourStr = elemJson.value("hoverColour", "#FFFFFF");
                        glm::vec4 const hoverColour = ParseColour(hoverColourStr);
                        std::string const font = elemJson.value("font", "default");
                        element =
                            std::make_unique<UIButton>(it->second, text, colour, hoverColour, scale, layer, position, textOffset, id, font);
                    } else if (type == "dropdown") {
                        std::string const resourceName = elemJson.value("resource", "missingResource");
                        auto const it = m_resourceMap.find(resourceName);
                        std::string const entryResourceName = elemJson.value("entryResource", "missingResource");
                        auto const eit = m_resourceMap.find(entryResourceName);
                        if (it == m_resourceMap.end() || eit == m_resourceMap.end()) throw std::runtime_error("Missing dropdown resource");
                        std::string const textTemplate = elemJson.value("text", "");
                        std::string const text = ProcessTextTemplate(textTemplate);
                        std::string const colourStr = elemJson.value("colour", "#FFFFFF");
                        glm::vec4 const colour = ParseColour(colourStr);
                        std::string const hoverColourStr = elemJson.value("hoverColour", "#FFFFFF");
                        glm::vec4 const hoverColour = ParseColour(hoverColourStr);
                        std::string const font = elemJson.value("font", "default");
                        std::vector<std::string> dropdownElements;
                        if (elemJson.contains("entries") && elemJson["entries"].is_array()) {
                            dropdownElements = elemJson["entries"].get<std::vector<std::string>>();
                        }
                        bool const visible = elemJson.value("visible", true);
                        element =
                            std::make_unique<UIDropdown>(it->second, eit->second, text, colour, hoverColour, scale, layer, position, textOffset, dropdownElements, id, font, visible);
                    } else if (type == "shape") {
                        std::string const shapeTypeStr = elemJson.value("shape", "rectangle");
                        ShapeType shapeType            = ShapeType::Rectangle;
                        if (shapeTypeStr == "circle") {
                            shapeType = ShapeType::Circle;
                        } else if (shapeTypeStr == "triangle") {
                            shapeType = ShapeType::Triangle;
                        } else if (shapeTypeStr == "graph") {
                            shapeType = ShapeType::Graph;
                        }

                        std::string const colourStr = elemJson.value("colour", "#FFFFFF");
                        glm::vec4 const colour      = ParseColour(colourStr);

                        float shapeWidth = elemJson.contains("width") || elemJson.contains("right") ? width : 100.0f;
                        float shapeHeight = elemJson.contains("height") || elemJson.contains("top") ? height : 100.0f;
                        // Dimensions are in design pixels; scale is applied once by the renderer.
                        if (!hasCanvas) {
                            shapeWidth *= scaleFactorX / std::min(scaleFactorX, scaleFactorY);
                            shapeHeight *= scaleFactorY / std::min(scaleFactorX, scaleFactorY);
                        }

                        element = std::make_unique<UIShape>(shapeType, colour, shapeWidth, shapeHeight, scale, layer, position, id);
                    } else {
                        LOG(WARNING) << "Unknown UI element type: " << type;
                        continue;
                    }

                    element->visible = elemJson.value("visible", true);
                    element->enabled = elemJson.value("enabled", true);
                    element->tabOrder = elemJson.value("tabOrder", -1);
                    if (auto *shape = dynamic_cast<UIShape *>(element.get())) {
                        auto const fill = elemJson.value("fill", "solid");
                        shape->fill = fill == "fade" ? 1 : fill == "glow" ? 2 : fill == "fadeUp" ? 3 : fill == "fadeDown" ? 4 : 0;
                    }
                    if (auto *button = dynamic_cast<UIButton *>(element.get())) {
                        button->size = {width > 0 ? width : float(button->resource.width),
                                        height > 0 ? height : float(button->resource.height)};
                        button->textScale = elemJson.value("textScale", 1.0f);
                        button->backgroundColour = ParseColour(elemJson.value("backgroundColour", "#00000000"));
                        if (elemJson.contains("hoverResource")) button->hoverResource = &m_resourceMap.at(elemJson["hoverResource"]);
                    }
                    if (auto *dropdown = dynamic_cast<UIDropdown *>(element.get())) {
                        dropdown->size = {width > 0 ? width : float(dropdown->resource.width),
                                          height > 0 ? height : float(dropdown->resource.height)};
                        dropdown->entryWidth = elemJson.value("entryWidth", dropdown->size.x);
                        dropdown->entryHeight = elemJson.value("entryHeight", dropdown->size.y);
                        dropdown->textScale = elemJson.value("textScale", 1.0f);
                        dropdown->maxVisibleRows = elemJson.value("maxVisibleRows", 8);
                        dropdown->showArrow = elemJson.value("showArrow", true);
                        if (elemJson.contains("hoverResource")) dropdown->hoverResource = &m_resourceMap.at(elemJson["hoverResource"]);
                        dropdown->popupColour = ParseColour(elemJson.value("popupColour", "#000080"));
                        dropdown->popupHighlightColour = ParseColour(elemJson.value("popupHighlightColour", "#00000000"));
                        dropdown->popupBorderColour = ParseColour(elemJson.value("popupBorderColour", "#00000000"));
                        if (dropdown->entryWidth <= 0 || dropdown->entryHeight <= 0)
                            throw std::runtime_error("Invalid dropdown row dimensions");
                    }
                    if (auto *image = dynamic_cast<UIImage *>(element.get())) {
                        image->cover = elemJson.value("fit", "stretch") == "cover";
                        image->size = {width > 0 ? width : float(image->resource.width),
                                       height > 0 ? height : float(image->resource.height)};
                    }

                    // Set up OnClick/OnHover callbacks if specified
                    if (elemJson.contains("onClick")) {
                        CHECK_F(type != "textfield", "Textfields can't have callbacks, use a button");
                        std::string const callbackName = elemJson["onClick"];
                        if (auto const it = callbacks.find(callbackName); it != callbacks.end()) {
                            element->SetOnClick(it->second);
                        } else {
                            LOG(WARNING) << "Callback not found: " << callbackName;
                        }
                    }

                    if (elemJson.contains("onHover")) {
                        CHECK_F(type != "textfield", "Textfields can't have callbacks, use a button");
                        std::string const callbackName = elemJson["onHover"];
                        if (auto const it = callbacks.find(callbackName); it != callbacks.end()) {
                            element->SetOnHover(it->second);
                        } else {
                            LOG(WARNING) << "Callback not found: " << callbackName;
                        }
                    }

                    elements.push_back(std::move(element));
                } catch (std::exception const &e) {
                    LOG(WARNING) << "Error parsing UI element: " << e.what();
                }
            }

            LOG(INFO) << "Loaded " << elements.size() << " UI elements from " << jsonPath;
        } catch (std::exception const &e) {
            LOG(WARNING) << "JSON parsing error in " << jsonPath << ": " << e.what();
        }

        // Sort the elements by layer number, so that alpha renders correctly
        std::stable_sort(elements.begin(), elements.end(), [](auto const &el1, auto const &el2) { return el1->layer > el2->layer; });

        return elements;
    }
} // namespace OpenNFS
