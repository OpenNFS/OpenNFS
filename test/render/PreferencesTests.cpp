#include "../../src/Preferences.h"
#include <chrono>
#include <iostream>

int main() {
    using namespace OpenNFS::Preferences;
    auto const directory = std::filesystem::temp_directory_path() /
        ("onfs-preferences-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto const path = directory / "settings.json";
    auto require = [](bool condition) {
        if (!condition) throw std::runtime_error("Preference persistence mismatch");
    };
    try {
        require(Load(path, directory).race.automaticTransmission);
        OpenNFS::UserSettings settings;
        settings.race.automaticTransmission = false;
        Save(path, Snapshot(settings));
        require(!Load(path, directory).race.automaticTransmission);
        std::ofstream(path) << R"({"futureSetting":42,"automaticTransmission":false})";
        std::ofstream(directory / "menu-music-excluded.txt") << "NFS_3/show1\nNFS_4/menu2\nNFS_3/show1\n";
        std::string const layout = "[Window][Tools]\nPos=30,40\nSize=400,300\n";
        std::ofstream(directory / "imgui.ini") << layout;
        auto migrated = Load(path, directory);
        require(!migrated.race.automaticTransmission);
        require(migrated.audio.excludedMenuSongs == std::vector<std::string>{"NFS_3/show1", "NFS_4/menu2"});
        require(migrated.debugWindowLayout == layout);
        migrated.audio.musicVolume = .7;
        migrated.audio.effectsVolume = .25f;
        migrated.classicMenu = true;
        migrated.display.hudTheme = OpenNFS::HudTheme::HighStakes;
        migrated.display.raceHud = false;
        migrated.display.analogHud = true;
        migrated.display.metricHud = false;
        migrated.display.rearViewMirror = false;
        migrated.display.legacyMinimap = true;
        migrated.display.debugOverlay = true;
        migrated.race.raceWeather = migrated.race.raceNight = true;
        migrated.race.preferOriginalPhysics = false;
        migrated.race.nRacers = 7;
        migrated.race.opponents.mode = OpenNFS::OpponentMode::SpecificCar;
        migrated.race.opponents.car = "ff50";
        Save(path, Snapshot(migrated));
        require(Snapshot(Load(path, directory)) == Snapshot(migrated));
        require(Read(path).at("futureSetting") == 42);
        // An explicitly empty playlist/layout overrides the old files on every launch.
        migrated.audio.excludedMenuSongs.clear();
        migrated.debugWindowLayout.clear();
        Save(path, Snapshot(migrated));
        require(Load(path, directory).audio.excludedMenuSongs.empty());
        require(Load(path, directory).debugWindowLayout.empty());
        std::ofstream(path) << R"({"automaticTransmission":"invalid"})";
        require(Load(path, directory).race.automaticTransmission);
        std::ofstream(path) << R"({"musicVolume":2,"effectsVolume":-1,"hudTheme":99,"opponentCount":-2,"opponentMode":1.5,"classicMenu":true,"excludedMenuSongs":[5,"NFS_4/menu1"]})";
        auto const invalid = Load(path, directory);
        require(invalid.audio.musicVolume == .35 && invalid.audio.effectsVolume == 1);
        require(invalid.display.hudTheme == OpenNFS::HudTheme::Automatic && invalid.race.nRacers == 0);
        require(invalid.race.opponents.mode == OpenNFS::OpponentMode::SameClass && invalid.classicMenu);
        require(invalid.audio.excludedMenuSongs == std::vector<std::string>{"NFS_4/menu1"});
        std::ofstream(path) << "invalid json";
        bool rejected = false;
        try { Save(path, Snapshot(settings)); }
        catch (std::exception const &) { rejected = true; }
        require(rejected); // Do not silently destroy a damaged preferences file.
        std::ifstream input(path);
        std::string contents;
        std::getline(input, contents);
        require(contents == "invalid json");
        input.close();
        std::filesystem::remove_all(directory);
    } catch (...) {
        std::filesystem::remove_all(directory);
        throw;
    }
    std::cout << "Preference migration, complete round trip, validation and file replacement passed\n";
}
