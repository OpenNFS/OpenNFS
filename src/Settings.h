#pragma once
#include "Race/OpponentSettings.h"
#include "Physics/PhysicsModels.h"
#include <cstdint>

namespace OpenNFS {
    enum class HudTheme { Automatic, HotPursuit, HighStakes };
    struct AudioSettings {
        double musicVolume{.35};
        float effectsVolume{1.f};
    };
    struct DisplaySettings {
        HudTheme hudTheme{HudTheme::Automatic};
        bool analogHud{}, rearViewMirror{true}, raceHud{true}, metricHud{true};
        bool legacyMinimap{}, debugOverlay{};
        int HudChoice() const { return raceHud ? int(hudTheme) : 3; }
        void SetHudChoice(int choice) {
            if (choice < 0 || choice > 3) return;
            raceHud = choice != 3;
            if (raceHud) hudTheme = HudTheme(choice);
        }
    };
    // Consumed when a race is constructed. Live rendering options belong to
    // ParamData; changing these setup values does not mutate an existing race.
    struct RaceSetup {
        std::uint32_t nRacers{};
        OpponentSettings opponents;
        bool automaticTransmission{}, raceWeather{}, raceNight{};
        PhysicsModel physicsModel{PhysicsModel::BULLET};
    };
}
