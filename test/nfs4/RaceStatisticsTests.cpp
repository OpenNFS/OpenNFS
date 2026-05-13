#include "../../src/Race/NFS4/RaceStatistics.h"
#include <iostream>

int main() {
    using namespace OpenNFS::NFS4;
    try {
        auto require=[](bool value) { if (!value) throw std::runtime_error("Race statistics mismatch"); };
        RaceStatistics state;
        state.lapStartTick=192;
        RaceStatisticsInput input;
        input.startTick=192; input.lapCount=2; input.rowCount=300; input.isLeader=true;
        input.tick=250; input.row=20; input.forwardSpeed=30;
        UpdateRaceStatistics(state,input);
        require(state.recordedLaps==0 && state.progressAtLastRow==20 && state.topSpeed==30);
        input.tick=4000; input.row=0; input.progress.completedLaps=1;
        UpdateRaceStatistics(state,input);
        require(state.lapTimes[0]==3808 && state.lapStartTick==4000 && !state.stopRequested);
        input.tick=7900; input.row=1; input.progress.completedLaps=2; input.forwardSpeed=40;
        UpdateRaceStatistics(state,input);
        require(state.lapTimes[1]==3900 && state.totalTimeTicks==7708);
        require(state.status==RaceStatus::Finished && state.stopRequested && state.progressAtLastRow==600);
        input.tick=8000; input.row=30;
        UpdateRaceStatistics(state,input);
        require(state.lastRowTick==7900 && state.totalTimeTicks==7708 && state.previousRow==30);
        int randomCalls{};
        input.random=[&] { ++randomCalls; return 16384; };
        input.limitReportedSpeed=true; input.maximumSpeed=35; input.forwardSpeed=50;
        UpdateRaceStatistics(state,input);
        require(randomCalls==1 && state.lapTopSpeeds[2]==34.25f && state.topSpeed==40);
        input.forwardSpeed=20;
        UpdateRaceStatistics(state,input);
        require(randomCalls==1);
        std::cout << "Race lap history, finish clock, row updates and random scheduling passed\n";
        return 0;
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
