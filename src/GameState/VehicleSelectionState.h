#pragma once

#include "MainMenuState.h"
#include "../Race/VehicleSelection.h"
#include "../Menu/CarMenuData.h"

namespace OpenNFS {
    class VehicleSelectionState : public IState {
      public:
        explicit VehicleSelectionState(GameContext &context);
        void OnEnter() override;
        void OnUpdate(float deltaTime) override;
        void OnExit() override;
        GameState GetNextState() const override;

      private:
        void SwitchVersion();
        void SelectCar(int direction);
        void LoadCar();
        void ChangeColour();
        void SelectColour(int index);
        void RefreshLabels();
        void RefreshPerformance();
        GameContext &m_context;
        InputManager m_inputManager;
        std::unique_ptr<UIManager> m_uiManager;
        std::unique_ptr<VehicleSelection> m_vehicleSelection;
        std::shared_ptr<Car> m_currentCar;
        std::vector<NfsAssetList> m_versions;
        std::vector<std::shared_ptr<CarMenuData>> m_cars;
        size_t m_version{0}, m_selection{0};
        bool m_loadPending{false};
        bool m_showPerformance{false};
        GameState m_nextState{GameState::VehicleSelection};
    };
} // namespace OpenNFS
