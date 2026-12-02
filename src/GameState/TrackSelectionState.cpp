#include "TrackSelectionState.h"
#include "../Menu/MenuCatalog.h"
#include "../Menu/TrackPreviewCache.h"
#include <algorithm>
#include "../UI/UIImage.h"

namespace OpenNFS {
    TrackSelectionState::TrackSelectionState(GameContext &context) : m_context(context), m_inputManager(context.window) {}

    void TrackSelectionState::OnEnter() {
        glfwSetWindowUserPointer(m_context.window.get(), &m_inputManager);
        m_nextState = GameState::TrackSelection;
        m_versions.clear();
        m_version = 0;
        for (auto const &assets : m_context.installedNFS) {
            if (assets.tracks.empty() || !HasMenuAssetLoader(assets.tag)) continue;
            if (assets.tag == m_context.loadedAssets.trackTag) m_version = m_versions.size();
            m_versions.push_back(assets);
        }
        UILayoutLoader::CallbackRegistry callbacks{
            {"onPlay", [this] { m_context.menuPage = "mainMenu"; m_nextState = GameState::MainMenu; }},
            {"onCollection", [this] { m_context.showroomOnly = true; m_nextState = GameState::VehicleSelection; }},
            {"onSettings", [this] { m_context.menuPage = "settings"; m_nextState = GameState::MainMenu; }},
            {"onBack", [this] { m_nextState = GameState::MainMenu; }},
            {"onGo", [this] { m_nextState = GameState::MainMenu; }},
            {"onTrack", [this] { SelectTrack(m_uiManager->GetSelection("trackName")); }},
            {"onVersion", [this] { if (!m_versions.empty()) { m_version = m_uiManager->GetSelection("version"); SwitchVersion(); } }}
        };
        m_uiManager = std::make_unique<UIManager>(m_context.MenuLayoutPath("trackSelection"), callbacks);
        SwitchVersion();
    }

    void TrackSelectionState::SwitchVersion() {
        m_tracks.clear();
        m_selection = 0;
        if (!m_versions.empty()) {
            m_tracks = m_versions[m_version].tracks;
            std::erase_if(m_tracks, [](auto const &id) { return id.empty() || id.starts_with('.'); });
            std::sort(m_tracks.begin(), m_tracks.end());
            m_context.loadedAssets.trackTag = m_versions[m_version].tag;
            for (size_t i = 0; i < m_tracks.size(); ++i)
                if (m_tracks[i] == m_context.loadedAssets.track) m_selection = i;
        }
        RefreshLabels();
    }

    void TrackSelectionState::SelectTrack(int index) {
        if (index < 0 || index >= static_cast<int>(m_tracks.size()) || index == m_selection) return;
        m_selection = index;
        RefreshLabels();
    }

    void TrackSelectionState::RefreshLabels() {
        m_modelPreview.reset();
        m_uiManager->SetText("routeLabel", "ROUTE PREVIEW");
        bool const available = !m_tracks.empty();
        auto &selection = m_context.loadedAssets;
        if (available) selection.track = m_tracks[m_selection];
        std::string const name = available ? TrackMenuValue(selection.trackTag, selection.track, "name", selection.track) : "No tracks available";
        std::vector<std::string> trackNames;
        for (auto const &track : m_tracks)
            trackNames.push_back(TrackMenuValue(selection.trackTag, track, "name", track));
        m_uiManager->SetOptions("trackName", std::move(trackNames), available ? static_cast<int>(m_selection) : -1);
        m_uiManager->SetEnabled("trackName", m_tracks.size() > 1);
        m_uiManager->SetText("trackName", name);
        m_uiManager->SetText("version", m_versions.empty() ? "No games installed" : std::string(magic_enum::enum_name(m_versions[m_version].tag)));
        m_uiManager->SetText("counter", available ? std::to_string(m_selection + 1) + " / " + std::to_string(m_tracks.size()) : "0 / 0");
        auto const preview = available ? TrackMenuValue(selection.trackTag, selection.track, "preview") : "";
        m_uiManager->SetImage("trackPreview", preview);
        m_uiManager->SetText("previewHint", preview.empty() ? "Preview unavailable" : "");
        if (auto route = m_uiManager->GetElementWithID("routePreview")) route->visible = false;
        if (available) {
            try {
                auto model = std::make_unique<TrackModelPreview>();
                bool const originalModel = model->Load(selection.trackTag, selection.track);
                if (preview.empty() || !originalModel) {
                    if (!m_context.trackPreviews) m_context.trackPreviews = std::make_shared<TrackPreviewCache>();
                    auto const &generated = m_context.trackPreviews->Get(selection.trackTag, selection.track, m_inputManager);
                    if (preview.empty()) {
                        auto scene = std::dynamic_pointer_cast<UIImage>(m_uiManager->GetElementWithID("trackPreview"));
                        if (scene) { scene->resource = generated.scene; scene->visible = true; }
                        m_uiManager->SetText("previewHint", "");
                    }
                    if (!originalModel) model->LoadRoute(generated.routePoints);
                }
                if (model->TriangleCount()) {
                    m_modelPreview = std::move(model);
                    auto route = std::dynamic_pointer_cast<UIImage>(m_uiManager->GetElementWithID("routePreview"));
                    if (route) { route->resource = m_modelPreview->Render(0); route->visible = true; }
                    m_uiManager->SetText("routeLabel", originalModel ? "3D TRACK" : "3D ROUTE");
                }
            } catch (std::exception const &error) {
                LOG(WARNING) << "Track model preview unavailable: " << error.what();
            }
        }
        std::vector<std::string> versions;
        for (auto const &assets : m_versions) versions.emplace_back(magic_enum::enum_name(assets.tag));
        m_uiManager->SetOptions("version", std::move(versions), static_cast<int>(m_version));
        m_uiManager->SetEnabled("version", m_versions.size() > 1);
        m_uiManager->SetEnabled("go", available);
    }

    void TrackSelectionState::OnUpdate(float const deltaTime) {
        m_inputManager.Scan(false);
        glfwSetInputMode(m_context.window.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        m_uiManager->HandleInput(m_inputManager);
        if (m_modelPreview) {
            auto route = std::dynamic_pointer_cast<UIImage>(m_uiManager->GetElementWithID("routePreview"));
            if (route) route->resource = m_modelPreview->Render(deltaTime);
        }
        m_uiManager->Render();
        if (m_uiManager->BackRequested()) m_nextState = GameState::MainMenu;
    }
    void TrackSelectionState::OnExit() { m_uiManager.reset(); m_modelPreview.reset(); }
    GameState TrackSelectionState::GetNextState() const { return m_nextState; }
} // namespace OpenNFS
