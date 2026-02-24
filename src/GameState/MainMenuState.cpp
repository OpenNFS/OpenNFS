#include "MainMenuState.h"
#include "../Loaders/CarLoader.h"
#include <algorithm>
#include <utility>
#include "../Menu/MenuCatalog.h"
#include "../Race/VehicleSelection.h"
#include "../UI/UIShape.h"
#include <cmath>

namespace OpenNFS {
    std::shared_ptr<Car> GameContext::LoadMenuCar() {
        auto const key = std::string(magic_enum::enum_name(loadedAssets.carTag)) + "/" + loadedAssets.car;
        if (!menuCar || menuCarKey != key) {
            menuCar = CarLoader::LoadCar(loadedAssets.carTag, loadedAssets.car);
            menuCarKey = key;
        }
        auto const &colours = menuCar->assetData.metadata.colours;
        if (!colours.empty()) {
            loadedAssets.colour = std::clamp(loadedAssets.colour, 0, static_cast<int>(colours.size()) - 1);
            menuCar->vehicleState.colour = colours[loadedAssets.colour].colour;
            menuCar->vehicleState.colourSecondary = colours[loadedAssets.colour].colourSecondary;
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
            {"onRaceMode", [this] { m_context.hotPursuit = m_uiManager->GetSelection("raceMode") == 1; RefreshSummary(); }},
            {"onQuickRace", [this] { m_pendingPage = "raceSetup"; }},
            {"onOnePlayer", [this] { m_pendingPage = "raceSetup"; }},
            {"onMultiplayer", [this] { m_pendingPage = "multiplayer"; }},
            {"onTheme", [this] {
                m_context.classicMenu = m_uiManager->GetSelection("theme") == 1;
                if (m_context.classicMenu) m_context.hotPursuit = false;
                m_pendingPage = "settings";
            }},
            {"onSettings", [this] { m_pendingPage = "settings"; }},
            {"onQuit", [this] { m_pendingPage = "quit"; }},
            {"onExit", [this] { m_nextState = GameState::Exit; }},
            {"onBack", [this] { m_pendingPage = "mainMenu"; }},
            {"onVehicleSelect", [this] { m_context.showroomOnly = false; m_nextState = GameState::VehicleSelection; }},
            {"onCollection", [this] { m_context.showroomOnly = true; m_nextState = GameState::VehicleSelection; }},
            {"onTrackSelect", [this] { m_nextState = GameState::TrackSelection; }},
            {"onStartRace", [this] { OnStartRaceClicked(); }},
            {"onOpponents", [this] { Config::get().nRacers = m_uiManager->GetSelection("opponents"); RefreshSummary(); }}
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
        auto const &selection = m_context.loadedAssets;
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
        m_uiManager->SetOptions("opponents", std::move(opponents), Config::get().nRacers);
        m_uiManager->SetText("theme", m_context.classicMenu ? "Style: Classic" : "Style: Modern");
        m_uiManager->SetText("carName", carFound ? carName : "Select a car");
        m_uiManager->SetText("trackName", trackFound ? TrackMenuValue(selection.trackTag, selection.track, "name", selection.track) : "Select a track");
        m_uiManager->SetText("opponents", "Opponents: " + std::to_string(Config::get().nRacers));
        m_uiManager->SetEnabled("race", carFound && trackFound && !m_context.hotPursuit);
        if (!m_context.classicMenu && carFound && !m_showroom && m_uiManager->GetElementWithID("showroomViewport")) {
            m_showroom = std::make_shared<VehicleSelection>(m_context.window, m_context.installedNFS, m_context.LoadMenuCar(), true);
            glfwSetWindowUserPointer(m_context.window.get(), &m_inputManager);
        }
    }

    void MainMenuState::OnUpdate(float const deltaTime) {
        m_inputManager.Scan();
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
