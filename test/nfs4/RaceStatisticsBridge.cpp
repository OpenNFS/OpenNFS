#include "../../src/Race/NFS4/RaceStatistics.h"
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif
// Flat oracle ABI: offsets are defined alongside the original image mapping in Python.
EXPORT void raceStatistics(int *state, float *speeds, int const *input, float forwardSpeed, float maximumSpeed) {
    using namespace OpenNFS::NFS4;
    RaceStatistics s;
    s.recordedLaps=state[0]; s.lapStartTick=state[1]; s.totalTimeTicks=state[2];
    s.leaderLapDifference=state[3]; s.previousRow=state[4]; s.progressAtLastRow=state[5];
    s.lastRowTick=state[6]; s.status=RaceStatus(state[7]); s.stopRequested=state[8]!=0;
    for (int i=0; i<8; ++i) { s.lapTimes[i]=state[9+i]; s.lapTopSpeeds[i]=speeds[i]; }
    s.topSpeed=speeds[8];
    RaceStatisticsInput p;
    p.tick=input[0]; p.startTick=input[1]; p.lapCount=input[2]; p.row=input[3]; p.rowCount=input[4];
    p.progress.completedLaps=input[5]; p.progress.reverseCrossings=input[6];
    p.playerMode=input[7]; p.vehicleIndex=input[8]; p.remoteProgress=input[9]; p.leaderLapTime=input[10];
    p.competitor=input[11]&1; p.limitReportedSpeed=input[11]&8; p.mayFinish=!(input[11]&0x80);
    p.remote=input[11]&0x200; p.reversed=input[12]!=0; p.unlimitedLaps=input[13]!=0; p.isLeader=input[14]!=0;
    int randomCalls{};
    p.random=[&] { ++randomCalls; return input[15]; };
    p.forwardSpeed=forwardSpeed; p.maximumSpeed=maximumSpeed;
    UpdateRaceStatistics(s,p);
    state[0]=s.recordedLaps; state[1]=s.lapStartTick; state[2]=s.totalTimeTicks;
    state[3]=s.leaderLapDifference; state[4]=s.previousRow; state[5]=s.progressAtLastRow;
    state[6]=s.lastRowTick; state[7]=int(s.status); state[8]=s.stopRequested;
    for (int i=0; i<8; ++i) { state[9+i]=s.lapTimes[i]; speeds[i]=s.lapTopSpeeds[i]; }
    speeds[8]=s.topSpeed; state[17]=randomCalls;
}
