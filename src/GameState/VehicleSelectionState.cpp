#include "VehicleSelectionState.h"
#include "../Loaders/CarLoader.h"
#include <algorithm>
#include "../Menu/MenuCatalog.h"
#include "../UI/UIShape.h"
#include "../UI/UIButton.h"
#include "../Menu/VehiclePerformance.h"

namespace OpenNFS {
    VehicleSelectionState::VehicleSelectionState(GameContext &context) : m_context(context), m_inputManager(context.window) {}

    void VehicleSelectionState::OnEnter() {
        glfwSetWindowUserPointer(m_context.window.get(), &m_inputManager);
        m_nextState = GameState::VehicleSelection;
        m_versions.clear();
        m_version = 0;
        for (auto const &assets : m_context.installedNFS) {
            if (assets.cars.empty() || !HasMenuCarLoader(assets.tag)) continue;
            if (assets.tag == m_context.loadedAssets.carTag) m_version = m_versions.size();
            m_versions.push_back(assets);
        }
        UILayoutLoader::CallbackRegistry callbacks{
            {"onPerformance", [this] { m_showPerformance = !m_showPerformance; RefreshPerformance(); }},
            {"onPlay", [this] { m_context.menuPage = "mainMenu"; m_nextState = GameState::MainMenu; }},
            {"onCollection", [this] { m_context.showroomOnly = true; m_uiManager->SetText("title", "GARAGE"); }},
            {"onSettings", [this] { m_context.menuPage = "settings"; m_nextState = GameState::MainMenu; }},
            {"onBack", [this] { m_nextState = GameState::MainMenu; }},
            {"onGo", [this] { m_nextState = GameState::MainMenu; }},
            {"onCar", [this] { SelectCar(m_uiManager->GetSelection("carName")); }},
            {"onColour", [this] { ChangeColour(); }},
            {"onSwatch0", [this] { SelectColour(0); }},
            {"onSwatch1", [this] { SelectColour(1); }},
            {"onSwatch2", [this] { SelectColour(2); }},
            {"onSwatch3", [this] { SelectColour(3); }},
            {"onSwatch4", [this] { SelectColour(4); }},
            {"onSwatch5", [this] { SelectColour(5); }},
            {"onSwatch6", [this] { SelectColour(6); }},
            {"onSwatch7", [this] { SelectColour(7); }},
            {"onVersion", [this] { if (!m_versions.empty()) { m_version = m_uiManager->GetSelection("version"); SwitchVersion(); } }}
        };
        m_uiManager = std::make_unique<UIManager>(m_context.MenuLayoutPath("vehicleSelection"), callbacks);
        m_uiManager->SetText("title", m_context.showroomOnly ? "GARAGE" : "CHOOSE CAR");
        SwitchVersion();
    }

    void VehicleSelectionState::SwitchVersion() {
        m_cars.clear();
        m_currentCar.reset();
        m_vehicleSelection.reset();
        m_selection = 0;
        m_loadPending = false;
        if (!m_versions.empty()) {
            auto const &assets = m_versions[m_version];
            m_context.loadedAssets.carTag = assets.tag;
            for (auto const &id : assets.cars) {
                if (id.empty() || id.starts_with('.') || id.starts_with("traffic") || id == "knoc") continue;
                auto data = std::make_shared<CarMenuData>(assets.tag, id);
                if (assets.tag == NFSVersion::NFS_3 || assets.tag == NFSVersion::NFS_4 || assets.tag == NFSVersion::MCO)
                    data = CarLoader::LoadCarMenuData(assets.tag, id);
                if (!data) continue;
                if (data->carName.empty()) data->carName = id;
                m_cars.push_back(data);
            }
            std::sort(m_cars.begin(), m_cars.end(), [](auto const &a, auto const &b) { return a->carName < b->carName; });
            for (size_t i = 0; i < m_cars.size(); ++i)
                if (m_cars[i]->id == m_context.loadedAssets.car) m_selection = i;
            m_loadPending = !m_cars.empty();
        }
        RefreshLabels();
    }

    void VehicleSelectionState::SelectCar(int index) {
        if (index < 0 || index >= static_cast<int>(m_cars.size()) || index == m_selection) return;
        m_selection = index;
        m_context.loadedAssets.colour = -1;
        m_loadPending = true;
    }

    void VehicleSelectionState::LoadCar() {
        m_loadPending = false;
        if (m_cars.empty()) return;
        m_context.loadedAssets.car = m_cars[m_selection]->id;
        m_currentCar = m_context.LoadMenuCar();
        m_vehicleSelection = std::make_unique<VehicleSelection>(m_context.window, m_context.installedNFS, m_currentCar);
        glfwSetWindowUserPointer(m_context.window.get(), &m_inputManager);
        RefreshLabels();
    }

    void VehicleSelectionState::ChangeColour() {
        SelectColour(m_uiManager->GetSelection("colour"));
    }

    void VehicleSelectionState::SelectColour(int selected) {
        if (!m_currentCar || m_currentCar->assetData.metadata.colours.empty()) return;
        auto const &colours = m_currentCar->assetData.metadata.colours;
        int &index = m_context.loadedAssets.colour;
        if (selected < 0 || selected >= static_cast<int>(colours.size())) return;
        index = selected;
        m_currentCar->vehicleState.colour = colours[index].colour;
        m_currentCar->vehicleState.colourSecondary = colours[index].colourSecondary;
        RefreshLabels();
    }

    void VehicleSelectionState::RefreshLabels() {
        RefreshPerformance();
        std::vector<std::string> carNames;
        for (auto const &car : m_cars) carNames.push_back(car->carName);
        m_uiManager->SetOptions("carName", std::move(carNames), m_cars.empty() ? -1 : static_cast<int>(m_selection));
        m_uiManager->SetEnabled("carName", m_cars.size() > 1);
        m_uiManager->SetText("carName", m_cars.empty() ? "No cars available" : m_cars[m_selection]->carName);
        if (!m_context.classicMenu && !m_cars.empty()) {
            auto const &name = m_cars[m_selection]->carName;
            auto const split = name.find(' ');
            m_uiManager->SetText("manufacturer", split == std::string::npos ? "" : name.substr(0, split));
            m_uiManager->SetText("carName", split == std::string::npos ? name : name.substr(split + 1));
        }
        m_uiManager->SetText("version", m_versions.empty() ? "No games installed" : std::string(magic_enum::enum_name(m_versions[m_version].tag)));
        m_uiManager->SetText("counter", m_cars.empty() ? "0 / 0" : std::to_string(m_selection + 1) + " / " + std::to_string(m_cars.size()));
        int const colour = m_context.loadedAssets.colour;
        std::string name = "Factory colour";
        if (!m_cars.empty() && colour >= 0) {
            auto const &names = m_cars[m_selection]->colorNames;
            name = colour < static_cast<int>(names.size()) ? names[colour] : "Colour " + std::to_string(colour + 1);
        }
        std::vector<std::string> versions;
        for (auto const &assets : m_versions) versions.emplace_back(magic_enum::enum_name(assets.tag));
        m_uiManager->SetOptions("version", std::move(versions), static_cast<int>(m_version));
        std::vector<std::string> colours;
        if (m_currentCar) {
            auto const &names = m_cars[m_selection]->colorNames;
            for (size_t i = 0; i < m_currentCar->assetData.metadata.colours.size(); ++i)
                colours.push_back(i < names.size() ? names[i] : "Colour " + std::to_string(i + 1));
        }
        m_uiManager->SetOptions("colour", std::move(colours), colour);
        m_uiManager->SetText("colour", name);
        for (int i = 0; i < 8; ++i) {
            auto swatch = std::dynamic_pointer_cast<UIButton>(m_uiManager->GetElementWithID("swatch" + std::to_string(i)));
            if (!swatch) continue;
            swatch->visible = m_currentCar && i < m_currentCar->assetData.metadata.colours.size();
            if (swatch->visible) {
                auto paint = m_currentCar->assetData.metadata.colours[i].colour;
                swatch->backgroundColour = {paint.r, paint.g, paint.b, 1};
                swatch->selected = i == colour;
            }
        }
        m_uiManager->SetEnabled("version", m_versions.size() > 1);
        m_uiManager->SetEnabled("colour", m_currentCar && !m_currentCar->assetData.metadata.colours.empty());
        m_uiManager->SetEnabled("go", bool(m_currentCar));
    }

    void VehicleSelectionState::RefreshPerformance() {
        VehiclePerformance const performance = m_currentCar ? DescribePerformance(m_currentCar->assetData, Config::get().display.metricHud)
                                                           : VehiclePerformance{{"Performance data unavailable"}, {}, {}};
        for (auto const &id : {"performancePanel", "performanceTitle", "torqueTitle", "torqueAxis", "torqueGraph"})
            if (auto element = m_uiManager->GetElementWithID(id)) element->visible = m_showPerformance;
        for (size_t row = 0; row < 7; ++row) {
            auto const id = "performanceRow" + std::to_string(row);
            m_uiManager->SetText(id, row < performance.lines.size() ? performance.lines[row] : "");
            if (auto element = m_uiManager->GetElementWithID(id)) element->visible = m_showPerformance;
        }
        m_uiManager->SetText("torqueAxis", performance.torqueAxis);
        m_uiManager->SetText("torqueTitle", performance.torque.empty() ? "" : "TORQUE CURVE (relative to peak)");
        if (auto graph = std::dynamic_pointer_cast<UIShape>(m_uiManager->GetElementWithID("torqueGraph"))) {
            graph->samples = performance.torque;
            graph->visible = m_showPerformance && !performance.torque.empty();
        }
        m_uiManager->SetText("performanceToggle", m_showPerformance ? "Hide performance" : "Performance");
    }

    void VehicleSelectionState::OnUpdate(float deltaTime) {
        m_inputManager.Scan(false);
        m_uiManager->HandleInput(m_inputManager);
        if (m_context.showroomOnly && !m_context.classicMenu) {
            auto tab = m_uiManager->GetElementWithID("activeTab");
            auto garage = m_uiManager->GetElementWithID("navGarage");
            if (tab && garage) tab->location.x = garage->location.x;
        }
        if (m_uiManager->BackRequested()) m_nextState = GameState::MainMenu;
        if (m_loadPending) LoadCar();
        m_uiManager->Render(100, 200);
        if (m_vehicleSelection) {
            auto const preview = std::dynamic_pointer_cast<UIShape>(m_uiManager->GetElementWithID("showroomViewport"));
            if (preview) {
                GLint viewport[4];
                glGetIntegerv(GL_VIEWPORT, viewport);
                glViewport(static_cast<GLint>(preview->location.x), static_cast<GLint>(preview->location.y),
                           static_cast<GLsizei>(preview->width * preview->scale), static_cast<GLsizei>(preview->height * preview->scale));
                glm::vec2 const cursor{m_inputManager.uiCursorX * Config::get().resX / std::max(1u, Config::get().windowSizeX),
                                       m_inputManager.uiCursorY * Config::get().resY / std::max(1u, Config::get().windowSizeY)};
                bool const inside = (m_context.classicMenu || (cursor.x > 500 * preview->scale && cursor.y > 160 * preview->scale && cursor.y < Config::get().resY - 120 * preview->scale)) &&
                    cursor.x >= preview->location.x && cursor.y >= preview->location.y &&
                    cursor.x < preview->location.x + preview->width * preview->scale &&
                    cursor.y < preview->location.y + preview->height * preview->scale;
                auto panel = std::dynamic_pointer_cast<UIShape>(m_uiManager->GetElementWithID("performancePanel"));
                bool const overPerformance = panel && panel->visible && cursor.x >= panel->location.x && cursor.y >= panel->location.y &&
                    cursor.x < panel->location.x + panel->width * panel->scale && cursor.y < panel->location.y + panel->height * panel->scale;
                m_vehicleSelection->Update(deltaTime, preview->width / preview->height, inside && !overPerformance && !m_uiManager->CapturedInput(), m_inputManager.scrollY, !m_context.classicMenu);
                glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            }
        }
        m_uiManager->Render(0, 99);
        glfwSetInputMode(m_context.window.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }

    void VehicleSelectionState::OnExit() {
        m_vehicleSelection.reset();
        m_currentCar.reset();
        m_uiManager.reset();
        glfwSetWindowUserPointer(m_context.window.get(), &m_inputManager);
    }
    GameState VehicleSelectionState::GetNextState() const { return m_nextState; }
} // namespace OpenNFS
