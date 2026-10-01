#include "../../src/Race/RaceField.h"
#include <array>
#include <stdexcept>

int main() {
    auto require = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Race field timing regression");
    };
    OpenNFS::RaceFieldTiming timing(1000);
    std::array<std::string, 3> names{"Player", "Ahead", "Behind"};
    std::array<std::array<float, 3>, 3> colours{{{1,0,0}, {0,1,0}, {0,0,1}}};
    for (int tick = 0; tick <= 100; ++tick) {
        double const seconds = tick * .1;
        std::array<double, 3> distances{std::fmod(980 + seconds * 20, 1000), std::fmod(990 + seconds * 20, 1000),
                                        std::fmod(970 + seconds * 20, 1000)};
        timing.Update(seconds, distances, names, colours);
    }
    auto field = timing.Field();
    require(field.size() == 3 && field[0].name == "Ahead" && field[1].player && field[2].name == "Behind");
    require(field[0].colour == colours[1] && field[1].colour == colours[0] && field[2].colour == colours[2]);
    require(field[0].gapSeconds && std::abs(*field[0].gapSeconds + .5) < .0001);
    require(field[2].gapSeconds && std::abs(*field[2].gapSeconds - .5) < .0001);
    std::array<double, 3> reset{600, 190, 170};
    timing.Update(10.1, reset, names);
    for (auto const &entry : timing.Field())
        if (!entry.player)
            require(!entry.gapSeconds);
}
