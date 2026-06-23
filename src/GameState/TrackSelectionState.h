#pragma once

#include "MainMenuState.h"
#include "../Menu/TrackModelPreview.h"

namespace OpenNFS {
    class TrackSelectionState : public IState {
      public:
        explicit TrackSelectionState(GameContext &context);
        void OnEnter() override;
        void OnUpdate(float deltaTime) override;
        void OnExit() override;
        GameState GetNextState() const override;

      private:
        void SwitchVersion();
        void SelectTrack(int direction);
        void RefreshLabels();
        GameContext &m_context;
        InputManager m_inputManager;
        std::unique_ptr<UIManager> m_uiManager;
        std::unique_ptr<TrackModelPreview> m_modelPreview;
        std::vector<NfsAssetList> m_versions;
        std::vector<std::string> m_tracks;
        size_t m_version{0}, m_selection{0};
        GameState m_nextState{GameState::TrackSelection};
    };
} // namespace OpenNFS
