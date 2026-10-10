#include "RaceLoadState.h"
#include "../Loaders/CarLoader.h"
#include "../Loaders/TrackLoader.h"
#include "../Race/RaceSession.h"

namespace OpenNFS {
    RaceLoadState::RaceLoadState(GameContext &context) : m_context(context) {
    }

    void RaceLoadState::OnEnter() {
        Config::get().race.ResolvePhysics(m_context.loadedAssets.carTag, m_context.loadedAssets.trackTag);
        if (m_context.menuMusic)
            m_context.menuMusic->Update(false, false, 0);
        CHECK_F(m_context.loadedAssets.trackTag != NFSVersion::UNKNOWN, "Unknown track type!");
        CHECK_F(m_context.loadedAssets.carTag != NFSVersion::UNKNOWN, "Unknown car type!");
        m_context.preparedRace.reset();
        m_stage = 0;
        m_presented = false;
        m_nextState = GameState::RaceLoad;
        m_screen = std::make_unique<RaceLoadingScreen>(m_context.loadedAssets.trackTag, m_context.loadedAssets.track);
    }

    void RaceLoadState::OnUpdate(float const deltaTime) {
        // Present the initial screen before starting any expensive work. Each
        // completed stage is presented by the normal main-loop buffer swap.
        if (!m_presented) {
            m_presented = true;
            m_screen->Render(0);
            return;
        }
        auto const &assets = m_context.loadedAssets;
        switch (m_stage) {
        case 0:
            m_track = TrackLoader::Load(assets.trackTag, assets.track, {Config::get().race.raceNight, Config::get().race.raceWeather});
            break;
        case 1:
            m_car = CarLoader::LoadCar(assets.carTag, assets.car);
            if (assets.colour >= 0 && assets.colour < static_cast<int>(m_car->assetData.metadata.colours.size())) {
                auto const &paint = m_car->assetData.metadata.colours[assets.colour];
                m_car->vehicleState.colour = paint.colour;
                m_car->vehicleState.colourSecondary = paint.colourSecondary;
            }
            break;
        case 2:
            m_context.preparedRace = std::make_shared<RaceSession>(m_context.window, m_context.logger, m_context.installedNFS, m_track,
                                                                   m_car, m_context.loadedAssets);
            break;
        default:
            m_nextState = GameState::Race;
            return;
        }
        ++m_stage;
        m_screen->Render(m_stage);
    }

    void RaceLoadState::OnExit() {
        m_screen.reset();
        m_car.reset();
        m_track.reset();
    }

    GameState RaceLoadState::GetNextState() const {
        return m_nextState;
    }
} // namespace OpenNFS
