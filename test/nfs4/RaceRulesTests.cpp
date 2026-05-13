#include "../../src/Race/NFS4/RaceRules.h"
#include <iostream>

int main() {
    using namespace OpenNFS::NFS4;
    try {
        auto require=[](bool value) { if (!value) throw std::runtime_error("Race rules mismatch"); };
        RoadScene road;
        road.rows.resize(300);
        SimulationVehicle player, opponent;
        player.parameters.road.playerVehicle=true;
        opponent.parameters.handling.vehicle.input.gears.maximumSpeed=100;
        RaceRules race(2);
        race.Register(player); race.Register(opponent);
        SimulationContext context;
        context.raceStartTick=192; context.tick=200;
        player.state.preparedRoad.contact.row=2;
        opponent.state.preparedRoad.contact.row=4;
        race.RecordStatistics(road,context); race.FinishTick(context);
        auto standing=race.Standing(0);
        require(standing.position==2 && standing.fieldSize==2 && standing.currentLapTicks==9);
        require(!standing.lastLapTicks && !standing.bestLapTicks);
        context.tick=4000;
        player.state.raceProgress.completedLaps=1;
        player.state.preparedRoad.contact.row=0;
        race.RecordStatistics(road,context); race.FinishTick(context);
        standing=race.Standing(0);
        require(standing.position==1 && standing.lap==2 && standing.lastLapTicks==3808);
        context.tick=8000;
        player.state.raceProgress.completedLaps=2;
        player.state.preparedRoad.contact.row=1;
        race.RecordStatistics(road,context); race.FinishTick(context);
        standing=race.Standing(0);
        require(standing.finished && standing.elapsedTicks==7808 && standing.currentLapTicks==4000);
        require(standing.bestLapTicks==3808 && standing.position==1);
        context.tick=9000;
        player.state.preparedRoad.contact.row=30;
        race.RecordStatistics(road,context); race.FinishTick(context);
        require(race.Standing(0).elapsedTicks==7808);
        std::cout << "Race-owned timing, ranking and finished HUD snapshots passed\n";
        return 0;
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
