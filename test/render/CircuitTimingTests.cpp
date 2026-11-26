#include "../../src/Race/CircuitTiming.h"
#include <array>
#include <iostream>

int main() {
    using OpenNFS::CircuitTiming;
    auto require = [](bool condition) { if (!condition) throw std::runtime_error("Circuit timing mismatch"); };
    CircuitTiming race(1000, 2);
    double time = 0;
    auto update = [&](double distance) { race.Update(time, std::array{distance, 990.}); time += .1; };
    update(990);
    update(0); // Leaving the grid is not a completed lap.
    require(race.LapTicks(0).empty());
    update(990); update(0); // Reversing over the line and coming back is not a lap.
    require(race.LapTicks(0).empty());
    for (int lap = 0; lap < 2; ++lap) {
        for (int distance = 10; distance < 1000; distance += 10) update(distance);
        update(0);
        require(race.LapTicks(0).size() == std::size_t(lap + 1));
        require(race.Standing(0).finished == (lap == 1));
    }
    auto const finish = race.Standing(0);
    update(10); update(20);
    require(race.Standing(0).elapsedTicks == finish.elapsedTicks && race.LapTicks(0).size() == 2);
    require(finish.position == 1 && finish.bestLapTicks && !race.Standing(1).finished);
    require(race.LapTicks(0)[0] + race.LapTicks(0)[1] == finish.elapsedTicks);
    CircuitTiming reset(1000, 1);
    reset.Update(0, std::array{0.});
    reset.Update(.1, std::array{990.});
    reset.Update(.2, std::array{0.});
    require(!reset.Standing(0).finished);
    reset.Update(.3, std::array{500.}); // Teleport must not award the missing half-lap.
    reset.Update(.4, std::array{990.});
    reset.Update(.5, std::array{0.});
    require(reset.LapTicks(0).empty());
    auto const paused = reset.Standing(0).elapsedTicks;
    reset.Update(.5, std::array{0.});
    require(reset.Standing(0).elapsedTicks == paused);
    std::cout << "Grid, final lap, reverse crossings, resets, ranking and frozen finish times passed\n";
}
