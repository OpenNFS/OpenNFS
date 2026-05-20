#include "../../src/Race/NFS3/CountdownPresentation.h"
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif
extern "C" EXPORT void countdownPresentation(int tick, int signal, int x, int y, int width, int height,
    int split, float const *advances, unsigned count, int *placement, float *values) {
    auto const result = OpenNFS::NFS3::PresentCountdown(tick, static_cast<OpenNFS::NFS3::StartSignal>(signal),
        x, y, width, height, split != 0, {advances, count});
    placement[0] = result.visible;
    placement[1] = result.x;
    placement[2] = result.y;
    values[0] = result.scale;
    values[1] = result.depth;
    for (unsigned i = 0; i < 9; ++i) values[i + 2] = result.rotation[i];
}
