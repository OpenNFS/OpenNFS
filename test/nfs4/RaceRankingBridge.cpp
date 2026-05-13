#include "../../src/Race/NFS4/RaceRanking.h"
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif
EXPORT void rankRace(int *records, unsigned count, int playerMode, unsigned *order) {
    using namespace OpenNFS::NFS4;
    std::vector<RankedRacer> racers(count);
    for (unsigned i=0; i<count; ++i) {
        auto const *record=records+i*7;
        auto &racer=racers[i];
        racer.competitor=record[0]&1; racer.excluded=record[0]&0x80;
        racer.networkPlayer=record[0]&4; racer.disconnected=record[5]!=0;
        racer.statistics.status=RaceStatus(record[1]);
        racer.statistics.progressAtLastRow=record[2];
        racer.statistics.lastRowTick=record[3];
        racer.statistics.totalTimeTicks=record[4];
    }
    auto const ranked=RankRaceField(racers,playerMode);
    order[0]=static_cast<unsigned>(ranked.size());
    for (unsigned i=0; i<ranked.size(); ++i) order[i+1]=ranked[i];
    for (unsigned i=0; i<count; ++i) records[i*7+6]=racers[i].position;
}
