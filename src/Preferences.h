#pragma once

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <json/json.hpp>
#include <stdexcept>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <type_traits>
#include "Settings.h"

namespace OpenNFS::Preferences {
    inline std::filesystem::path Path() {
        auto environment = [](char const *name) {
            auto value = std::getenv(name);
            return value ? std::filesystem::path(value) : std::filesystem::path{};
        };
#ifdef _WIN32
        auto root = environment("LOCALAPPDATA");
#elif defined(__APPLE__)
        auto root = environment("HOME");
        if (!root.empty()) root /= "Library/Application Support";
#else
        auto root = environment("XDG_CONFIG_HOME");
        if (root.empty()) {
            root = environment("HOME");
            if (!root.empty()) root /= ".config";
        }
#endif
        if (root.empty()) throw std::runtime_error("No user settings directory available");
        return root / "OpenNFS/settings.json";
    }

    inline nlohmann::json Read(std::filesystem::path const &path) {
        if (!std::filesystem::exists(path)) return nlohmann::json::object();
        std::ifstream input(path);
        if (!input) throw std::runtime_error("Cannot read " + path.string());
        auto document = nlohmann::json::parse(input);
        if (!document.is_object()) throw std::runtime_error("Settings must be a JSON object");
        return document;
    }

    inline nlohmann::json Snapshot(UserSettings const &settings) {
        auto const &audio = settings.audio;
        auto const &display = settings.display;
        auto const &race = settings.race;
        return {
            {"automaticTransmission", race.automaticTransmission},
            {"musicVolume", audio.musicVolume}, {"effectsVolume", audio.effectsVolume},
            {"excludedMenuSongs", audio.excludedMenuSongs}, {"classicMenu", settings.classicMenu},
            {"hudTheme", int(display.hudTheme)}, {"raceHud", display.raceHud},
            {"analogHud", display.analogHud}, {"metricHud", display.metricHud},
            {"rearViewMirror", display.rearViewMirror}, {"legacyMinimap", display.legacyMinimap},
            {"debugOverlay", display.debugOverlay}, {"debugWindowLayout", settings.debugWindowLayout},
            {"raceWeather", race.raceWeather}, {"raceNight", race.raceNight},
            {"preferOriginalPhysics", race.preferOriginalPhysics}, {"opponentCount", race.nRacers},
            {"opponentMode", int(race.opponents.mode)}, {"opponentCar", race.opponents.car}
        };
    }

    inline UserSettings Load(std::filesystem::path const &path, std::filesystem::path const &legacyDirectory) {
        auto const document = Read(path);
        UserSettings settings;
        auto boolean = [&](char const *key, bool &value) {
            auto found = document.find(key);
            if (found != document.end() && found->is_boolean()) value = found->get<bool>();
        };
        auto number = [&](char const *key, auto &value, double low, double high) {
            auto found = document.find(key);
            if (found == document.end() || !found->is_number()) return;
            double const candidate = found->get<double>();
            if (std::isfinite(candidate) && candidate >= low && candidate <= high)
                value = static_cast<std::remove_reference_t<decltype(value)>>(candidate);
        };
        auto integer = [&](char const *key, auto &value, int low, int high) {
            auto found = document.find(key);
            if (found != document.end() && found->is_number_integer()) number(key, value, low, high);
        };
        auto string = [&](char const *key, std::string &value) {
            auto found = document.find(key);
            if (found != document.end() && found->is_string()) value = found->get<std::string>();
        };
        auto &audio = settings.audio;
        auto &display = settings.display;
        auto &race = settings.race;
        boolean("automaticTransmission", race.automaticTransmission);
        number("musicVolume", audio.musicVolume, 0, 1);
        number("effectsVolume", audio.effectsVolume, 0, 1);
        boolean("classicMenu", settings.classicMenu);
        int theme = int(display.hudTheme);
        integer("hudTheme", theme, 0, 2);
        display.hudTheme = HudTheme(theme);
        boolean("raceHud", display.raceHud);
        boolean("analogHud", display.analogHud);
        boolean("metricHud", display.metricHud);
        boolean("rearViewMirror", display.rearViewMirror);
        boolean("legacyMinimap", display.legacyMinimap);
        boolean("debugOverlay", display.debugOverlay);
        boolean("raceWeather", race.raceWeather);
        boolean("raceNight", race.raceNight);
        boolean("preferOriginalPhysics", race.preferOriginalPhysics);
        integer("opponentCount", race.nRacers, 0, 7);
        int opponents = int(race.opponents.mode);
        integer("opponentMode", opponents, 0, 3);
        race.opponents.mode = OpponentMode(opponents);
        string("opponentCar", race.opponents.car);
        string("debugWindowLayout", settings.debugWindowLayout);

        if (auto excluded = document.find("excludedMenuSongs"); excluded != document.end()) {
            if (excluded->is_array())
                for (auto const &id : *excluded)
                    if (id.is_string()) audio.excludedMenuSongs.push_back(id.get<std::string>());
        } else {
            std::ifstream legacy(legacyDirectory / "menu-music-excluded.txt");
            for (std::string line; std::getline(legacy, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) audio.excludedMenuSongs.push_back(line);
            }
        }
        std::sort(audio.excludedMenuSongs.begin(), audio.excludedMenuSongs.end());
        audio.excludedMenuSongs.erase(std::unique(audio.excludedMenuSongs.begin(), audio.excludedMenuSongs.end()), audio.excludedMenuSongs.end());
        if (!document.contains("debugWindowLayout")) {
            std::ifstream legacy(legacyDirectory / "imgui.ini");
            if (legacy) settings.debugWindowLayout.assign(std::istreambuf_iterator<char>(legacy), {});
        }
        return settings;
    }

    inline void Save(std::filesystem::path const &path, nlohmann::json const &snapshot) {
        // Merge owned keys without discarding settings from a newer version.
        auto document = Read(path);
        document.update(snapshot);
        auto const contents = document.dump(4) + '\n';
        std::filesystem::create_directories(path.parent_path());
        auto temporary = path;
        temporary += ".tmp";
        std::ofstream output(temporary);
        output << contents;
        output.close();
        if (!output) throw std::runtime_error("Cannot write " + temporary.string());
        std::filesystem::rename(temporary, path);
    }
}
