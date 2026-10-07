#pragma once
#include <glm/glm.hpp>
#include <json/json.hpp>
#include <fstream>
#include <string>

namespace OpenNFS {
    struct MenuTheme {
        std::string buttonResource, hoverResource;
        glm::vec4 text{1}, hover{1}, title{1};
        static MenuTheme Load(std::string const &path) {
            std::ifstream input(path);
            auto const styles = nlohmann::json::parse(input).at("styles");
            auto colour = [](std::string const &hex) {
                auto const rgb = std::stoul(hex.substr(1), nullptr, 16);
                return glm::vec4(float((rgb >> 16) & 255) / 255, float((rgb >> 8) & 255) / 255, float(rgb & 255) / 255, 1);
            };
            auto const &button = styles.at("button");
            return {button.at("resource"), button.at("hoverResource"), colour(button.at("colour")),
                    colour(button.at("hoverColour")), colour(styles.at("title").at("colour"))};
        }
    };
}
