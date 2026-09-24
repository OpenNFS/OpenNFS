#include "../../src/Camera/NFS3/CanPlayback.h"
#include "../../lib/LibOpenNFS/NFS3/CameraSelection.h"

#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif

EXPORT unsigned selectRaceIntro(unsigned raceMode, unsigned sessionMode, bool reversed, unsigned char playerFlags) {
    return LibOpenNFS::NFS3::SelectRaceIntro({raceMode, sessionMode, reversed, playerFlags});
}

EXPORT int sampleCan(OpenNFS::NFS3::CanKeyframe const *frames, unsigned count, unsigned interval,
                     unsigned ticks, bool loop, OpenNFS::NFS3::CanPose *pose) {
    return OpenNFS::NFS3::SampleCan({frames, count}, interval, ticks, loop, *pose);
}
