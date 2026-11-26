#include "MainMenuState.h"
#include "../Physics/PhysicsCompatibility.h"
#include "../Loaders/CarLoader.h"
#include <algorithm>
#include <utility>
#include "../Menu/MenuCatalog.h"
#include "../Menu/RaceResultsPage.h"
#include "../Race/VehicleSelection.h"
#include "../UI/UIShape.h"
#include "../Audio/AudioOutput.h"
#include <cmath>

namespace OpenNFS {
    std::shared_ptr<Car> GameContext::LoadMenuCar() {
        auto const key = std::string(magic_enum::enum_name(loadedAssets.carTag)) + "/" + loadedAssets.car;
        if (!menuCar || menuCarKey != key) {
            auto found = std::find_if(recentMenuCars.begin(), recentMenuCars.end(),
                                      [&](auto const &entry) { return entry.first == key; });
            auto car = found == recentMenuCars.end() ? CarLoader::LoadCar(loadedAssets.carTag, loadedAssets.car) : found->second;
            if (found != recentMenuCars.end()) recentMenuCars.erase(found);
            recentMenuCars.emplace_front(key, car);
            constexpr size_t maxCachedMenuCars = 4;
            if (recentMenuCars.size() > maxCachedMenuCars) recentMenuCars.pop_back();
            menuCar = std::move(car);
            menuCarKey = key;
        }
        auto const &colours = menuCar->assetData.metadata.colours;
        if (!colours.empty()) {
            loadedAssets.colour = std::clamp(loadedAssets.colour, 0, static_cast<int>(colours.size()) - 1);
            menuCar->SetColour(colours[loadedAssets.colour]);
        } else loadedAssets.colour = -1;
        return menuCar;
    }
    MainMenuState::MainMenuState(GameContext &context) : m_context(context), m_inputManager(context.window) {}

    void MainMenuState::OnEnter() {
        glfwSetWindowUserPointer(m_context.window.get(), &m_inputManager);
        m_nextState = GameState::MainMenu;
        m_pendingPage.clear();
        m_callbacks = {
            {"onPlay", [this] { m_pendingPage = "mainMenu"; }},
            {"onRaceAgain", [this] { m_nextState = GameState::RaceLoad; }},
            {"onRaceMode", [this] { m_context.hotPursuit = m_uiManager->GetSelection("raceMode") == 1; RefreshSummary(); }},
            {"onQuickRace", [this] { m_pendingPage = "raceSetup"; }},
            {"onOnePlayer", [this] { m_pendingPage = "raceSetup"; }},
            {"onMultiplayer", [this] { m_pendingPage = "multiplayer"; }},
            {"onTheme", [this] {
                m_context.classicMenu = m_uiManager->GetSelection("theme") == 1;
                Config::get().classicMenu = m_context.classicMenu;
                if (m_context.classicMenu) m_context.hotPursuit = false;
                m_pendingPage = "settings";
            }},
            {"onMusicVolume", [this] { Config::get().audio.musicVolume = m_uiManager->GetValue("musicVolume"); }},
            {"onEffectsVolume", [this] {
                Config::get().audio.effectsVolume = m_uiManager->GetValue("effectsVolume");
                AudioOutput::SetEffectsVolume(Config::get().audio.effectsVolume);
            }},
            {"onSettings", [this] { m_pendingPage = "settings"; }},
            {"onWeather", [this] { Config::get().race.raceWeather = m_uiManager->GetSelection("weather") == 1; }},
            {"onNight", [this] { Config::get().race.raceNight = m_uiManager->GetSelection("night") == 1; }},
            {"onPhysics", [this] {
                auto &config = Config::get();
                bool const original = m_uiManager->GetSelection("physics") == 1;
                config.race.preferOriginalPhysics = original;
                config.race.physicsModel = !original ? PhysicsModel::BULLET :
                    m_context.loadedAssets.carTag == NFSVersion::NFS_3 ? PhysicsModel::NFS3_PC : PhysicsModel::NFS4_PC;
                RefreshSummary();
            }},
            {"onTransmission", [this] {
                auto &config = Config::get();
                config.race.automaticTransmission = m_uiManager->GetSelection("transmission") == 1;
                config.SavePreferences();
            }},
            {"onRaceHud", [this] {
                int const choice = m_uiManager->GetSelection("raceHud");
                Config::get().display.SetHudChoice(choice);
            }},
            {"onDebugTools", [this] { Config::get().display.debugOverlay = m_uiManager->GetSelection("debugTools") == 1; }},
            {"onRearView", [this] { Config::get().display.rearViewMirror = m_uiManager->GetSelection("rearView") == 0; }},
            {"onMinimap", [this] { Config::get().display.legacyMinimap = m_uiManager->GetSelection("minimap") == 1; }},
            {"onHudInstruments", [this] { Config::get().display.analogHud = m_uiManager->GetSelection("hudInstruments") == 1; }},
            {"onHudUnits", [this] { Config::get().display.metricHud = m_uiManager->GetSelection("hudUnits") == 0; }},
            {"onMusicSong", [this] { m_musicSelection = m_uiManager->GetSelection("musicSong"); RefreshSummary(); }},
            {"onMusicEligible", [this] {
                if (m_context.menuMusic) m_context.menuMusic->SetEligible(m_musicSelection, m_uiManager->GetSelection("musicEligible") == 0);
                RefreshSummary();
            }},
            {"onQuit", [this] { m_pendingPage = "quit"; }},
            {"onExit", [this] { m_nextState = GameState::Exit; }},
            {"onBack", [this] { m_pendingPage = "mainMenu"; }},
            {"onVehicleSelect", [this] { m_context.showroomOnly = false; m_nextState = GameState::VehicleSelection; }},
            {"onCollection", [this] { m_context.showroomOnly = true; m_nextState = GameState::VehicleSelection; }},
            {"onTrackSelect", [this] { m_nextState = GameState::TrackSelection; }},
            {"onStartRace", [this] { OnStartRaceClicked(); }},
            {"onOpponents", [this] { Config::get().race.nRacers = m_uiManager->GetSelection("opponents"); RefreshSummary(); }},
            {"onOpponentCars", [this] {
                int const choice = m_uiManager->GetSelection("opponentCars");
                if (choice < 0 || choice >= static_cast<int>(m_opponentChoices.size())) return;
                auto &settings = Config::get().race.opponents;
                settings.mode = choice < 3 ? static_cast<OpponentMode>(choice) : OpponentMode::SpecificCar;
                settings.car = m_opponentChoices[choice];
            }}
        };
        m_uiManager = std::make_unique<UIManager>(m_context.MenuLayoutPath(m_context.menuPage), m_callbacks);
        RefreshSummary();
        glfwSetInputMode(m_context.window.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }

    void MainMenuState::ShowPage(std::string const &page) {
        m_context.menuPage = page;
        m_uiManager->LoadLayout(m_context.MenuLayoutPath(page), m_callbacks);
        RefreshSummary();
    }

    void MainMenuState::RefreshSummary() {
        if (m_context.menuPage == "raceResults" && m_context.raceResults)
            PopulateRaceResults(*m_uiManager, *m_context.raceResults);
        m_uiManager->SetValue("musicVolume", static_cast<float>(Config::get().audio.musicVolume));
        m_uiManager->SetValue("effectsVolume", Config::get().audio.effectsVolume);
        m_uiManager->SetOptions("weather", {"Weather: Off", "Weather: On"}, Config::get().race.raceWeather ? 1 : 0);
        m_uiManager->SetOptions("night", {"Time: Day", "Time: Night"}, Config::get().race.raceNight ? 1 : 0);
        bool const trackConditions = m_context.loadedAssets.trackTag == NFSVersion::NFS_3 ||
                                     m_context.loadedAssets.trackTag == NFSVersion::NFS_4;
        m_uiManager->SetEnabled("weather", trackConditions);
        m_uiManager->SetEnabled("night", trackConditions);
        m_uiManager->SetOptions("transmission", {"Transmission: Manual", "Transmission: Auto"}, Config::get().race.automaticTransmission ? 1 : 0);
        m_uiManager->SetOptions("raceHud", {"HUD: Automatic", "HUD: NFS3", "HUD: NFS4", "HUD: Off"},
                                Config::get().display.HudChoice());
        m_uiManager->SetOptions("hudInstruments", {"Gauges: Digital", "Gauges: Analog"}, Config::get().display.analogHud ? 1 : 0);
        m_uiManager->SetOptions("minimap", {"Map: NFS3", "Map: Legacy"}, Config::get().display.legacyMinimap ? 1 : 0);
        m_uiManager->SetOptions("debugTools", {"Debug tools: Off", "Debug tools: On"}, Config::get().display.debugOverlay ? 1 : 0);
        m_uiManager->SetOptions("rearView", {"Mirror: On", "Mirror: Off"}, Config::get().display.rearViewMirror ? 0 : 1);
        m_uiManager->SetOptions("hudUnits", {"Speed: km/h", "Speed: mph"}, Config::get().display.metricHud ? 0 : 1);
        if (m_context.menuMusic) {
            auto const &songs = m_context.menuMusic->Songs();
            std::vector<std::string> titles;
            for (auto const &song : songs) titles.push_back(song.title);
            m_uiManager->SetOptions("musicSong", std::move(titles), m_musicSelection);
            bool const valid = m_musicSelection >= 0 && m_musicSelection < static_cast<int>(songs.size());
            m_uiManager->SetOptions("musicEligible", {"Include in playlist", "Exclude from playlist"},
                                    valid && !songs[m_musicSelection].eligible ? 1 : 0);
            m_uiManager->SetEnabled("musicEligible", valid);
            m_uiManager->SetEnabled("musicSong", !songs.empty());
        }
        auto const &selection = m_context.loadedAssets;
        auto &config = Config::get();
        bool const nfs3Pair = CheckPhysicsCompatibility(PhysicsModel::NFS3_PC, selection.carTag, selection.trackTag).supported;
        bool const nfs4Pair = CheckPhysicsCompatibility(PhysicsModel::NFS4_PC, selection.carTag, selection.trackTag).supported;
        // Changing the car or track must not leave an incompatible simulation selected.
        config.race.ResolvePhysics(selection.carTag, selection.trackTag);
        std::vector<std::string> physicsOptions{"Physics: Bullet"};
        if (nfs3Pair) physicsOptions.push_back("Physics: NFS3");
        if (nfs4Pair) physicsOptions.push_back("Physics: High Stakes");
        m_uiManager->SetOptions("physics", std::move(physicsOptions), config.race.physicsModel != PhysicsModel::BULLET ? 1 : 0);
        m_uiManager->SetEnabled("physics", nfs3Pair || nfs4Pair);

        m_uiManager->SetEnabled("transmission", true);
        m_uiManager->SetText("physicsNotice", config.race.physicsModel == PhysicsModel::NFS3_PC ? "NFS3 physics for player and opponents." :
            config.race.physicsModel == PhysicsModel::NFS4_PC ? "High Stakes physics for player and opponents." :
            nfs3Pair || nfs4Pair ? "Bullet physics for player and opponents." :
            "Original physics needs a matching car and track. Using Bullet.");
        if (m_uiManager->GetElementWithID("opponentCars")) {
            if (m_opponentCatalogVersion != selection.carTag) {
                m_opponentCatalog = LoadOpponentCatalog(selection.carTag);
                m_opponentCatalogVersion = selection.carTag;
            }
            std::vector<std::string> names{"Rivals: Same class", "Rivals: Mixed", "Rivals: Same car"};
            m_opponentChoices.assign(3, "");
            auto const &settings = Config::get().race.opponents;
            int selected = settings.mode == OpponentMode::SpecificCar ? 0 : static_cast<int>(settings.mode);
            for (auto const &car : m_opponentCatalog) {
                auto const roster = SelectOpponentRoster(m_opponentCatalog, selection.car,
                                                         {OpponentMode::SpecificCar, car->id}, 1);
                if (roster.front() != car->id) continue;
                if (settings.mode == OpponentMode::SpecificCar && settings.car == car->id) selected = static_cast<int>(names.size());
                names.push_back(car->carName);
                m_opponentChoices.push_back(car->id);
            }
            m_uiManager->SetOptions("opponentCars", std::move(names), selected);
            if (selected == 0 && settings.mode == OpponentMode::SpecificCar) {
                Config::get().race.opponents.mode = OpponentMode::SameClass;
                Config::get().race.opponents.car.clear();
            }
        }
        std::string carName = selection.car;
        bool carFound = false, trackFound = false;
        for (auto const &assets : m_context.installedNFS) {
            if (assets.tag == selection.carTag && HasMenuAssetLoader(assets.tag))
                carFound = std::find(assets.cars.begin(), assets.cars.end(), selection.car) != assets.cars.end();
            if (assets.tag == selection.trackTag && HasMenuAssetLoader(assets.tag))
                trackFound = std::find(assets.tracks.begin(), assets.tracks.end(), selection.track) != assets.tracks.end();
        }
        if (carFound && (selection.carTag == NFSVersion::NFS_3 || selection.carTag == NFSVersion::NFS_4 || selection.carTag == NFSVersion::MCO)) {
            auto data = CarLoader::LoadCarMenuData(selection.carTag, selection.car);
            carFound = bool(data);
            if (data && !data->carName.empty()) carName = data->carName;
        }
        m_uiManager->SetOptions("theme", {"Style: Modern", "Style: Classic"}, m_context.classicMenu ? 1 : 0);
        m_uiManager->SetOptions("raceMode", {"Single Race", "Hot Pursuit"}, m_context.hotPursuit ? 1 : 0);
        if (!m_context.classicMenu && (m_context.menuPage == "mainMenu" || m_context.menuPage == "raceSetup"))
            m_uiManager->SetText("title", m_context.hotPursuit ? "Hot Pursuit" : "Quick race");
        m_uiManager->SetText("modeHint", m_context.hotPursuit ? "Pursuit gameplay is not available yet." : "");
        std::vector<std::string> opponents;
        for (int i = 0; i < 8; ++i) opponents.push_back("Opponents: " + std::to_string(i));
        m_uiManager->SetOptions("opponents", std::move(opponents), Config::get().race.nRacers);
        m_uiManager->SetText("theme", m_context.classicMenu ? "Style: Classic" : "Style: Modern");
        m_uiManager->SetText("carName", carFound ? carName : "Select a car");
        m_uiManager->SetText("trackName", trackFound ? TrackMenuValue(selection.trackTag, selection.track, "name", selection.track) : "Select a track");
        m_uiManager->SetText("opponents", "Opponents: " + std::to_string(Config::get().race.nRacers));
        m_uiManager->SetEnabled("race", carFound && trackFound && !m_context.hotPursuit);
        if (!m_context.classicMenu && carFound && !m_showroom && m_uiManager->GetElementWithID("showroomViewport")) {
            m_showroom = std::make_shared<VehicleSelection>(m_context.window, m_context.installedNFS, m_context.LoadMenuCar(), true);
            glfwSetWindowUserPointer(m_context.window.get(), &m_inputManager);
        }
    }

    void MainMenuState::OnUpdate(float const deltaTime) {
        m_inputManager.Scan(false);
        glfwSetInputMode(m_context.window.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        m_uiManager->HandleInput(m_inputManager);
        if (m_uiManager->BackRequested())
            m_pendingPage = m_context.menuPage == "mainMenu" ? "quit" : "mainMenu";
        // Switching layouts is deferred until all callbacks have returned.
        if (!m_pendingPage.empty()) {
            auto const page = std::exchange(m_pendingPage, {});
            ShowPage(page);
        }
        m_sirenTime = std::fmod(m_sirenTime + deltaTime, 2.4f);
        for (int side = 0; side < 2; ++side) {
            auto glow = std::dynamic_pointer_cast<UIShape>(m_uiManager->GetElementWithID(side ? "sirenBlue" : "sirenRed"));
            if (glow) {
                float const wave = std::max(0.0f, std::sin(m_sirenTime * glm::two_pi<float>() / 2.4f + side * glm::pi<float>()));
                glow->colour.a = m_context.hotPursuit ? 0.85f * wave * wave * wave : 0.0f;
            }
        }
        m_uiManager->Render(100, 200);
        auto preview = std::dynamic_pointer_cast<UIShape>(m_uiManager->GetElementWithID("showroomViewport"));
        if (m_showroom && preview && !m_context.classicMenu) {
            GLint viewport[4]; glGetIntegerv(GL_VIEWPORT, viewport);
            glViewport(int(preview->location.x), int(preview->location.y), int(preview->width * preview->scale), int(preview->height * preview->scale));
            m_showroom->Update(deltaTime, preview->width / preview->height, false, 0, true);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        }
        m_uiManager->Render(0, 99);
    }

    void MainMenuState::OnExit() { m_showroom.reset(); m_uiManager.reset(); }
    GameState MainMenuState::GetNextState() const { return m_nextState; }
    void MainMenuState::OnStartRaceClicked() {
        auto button = m_uiManager->GetElementWithID("race");
        if (button && button->enabled) m_nextState = GameState::RaceLoad;
    }
} // namespace OpenNFS
