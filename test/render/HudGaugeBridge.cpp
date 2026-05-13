#include "../../src/UI/HudGauges.h"
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif
EXPORT void hudNeedle(int tachometer, float reading, float left, float top, float right, float bottom, float *vertices) {
    auto const needle = OpenNFS::HudGauges::HighStakesNeedle(tachometer ? OpenNFS::HudGauges::GaugeKind::Tachometer :
        OpenNFS::HudGauges::GaugeKind::Speedometer, reading, left, top, right, bottom);
    for (int i = 0; i < 3; ++i) {
        vertices[i * 2] = needle[i].x;
        vertices[i * 2 + 1] = needle[i].y;
    }
}
EXPORT void nfs3HudNeedle(int tachometer, float reading, float left, float top, float right, float bottom, float *vertices) {
    auto const needle = OpenNFS::HudGauges::HotPursuitNeedle(tachometer ? OpenNFS::HudGauges::GaugeKind::Tachometer :
        OpenNFS::HudGauges::GaugeKind::Speedometer, reading, left, top, right, bottom);
    for (int i = 0; i < 3; ++i) {
        vertices[i * 2] = needle[i].x;
        vertices[i * 2 + 1] = needle[i].y;
    }
}
