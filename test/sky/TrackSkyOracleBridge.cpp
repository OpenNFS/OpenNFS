#include "../../src/Renderer/NFS4/HorizonProjection.h"
#include <initializer_list>

#ifdef _WIN32
#define SKY_EXPORT extern "C" __declspec(dllexport)
#else
#define SKY_EXPORT extern "C"
#endif

SKY_EXPORT void projectHorizon(float const *input, float *output) {
    auto const projection=OpenNFS::NFS4::ProjectHorizon(
        {input[0],input[1],input[2]},input[3],input[4],input[5],input[6]);
    unsigned i=0;
    for (auto const point : {projection.bottom,projection.top,projection.next})
        for (unsigned axis=0; axis<3; ++axis) output[i++]=point[axis];
    output[9]=projection.phase;
}
