#include "../../src/Race/NFS3/RaceStart.h"

#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif

EXPORT void raceStart(int tick, int *signal, int *running, int *sound, unsigned *colour) {
    OpenNFS::NFS3::RaceStartState state{static_cast<OpenNFS::NFS3::StartSignal>(*signal), *running != 0};
    auto const event = OpenNFS::NFS3::StepRaceStart(state, tick);
    *signal = static_cast<int>(state.signal);
    *running = state.running;
    *sound = event ? static_cast<int>(event->soundIndex) : -1;
    *colour = event ? event->colour : 0;
}
