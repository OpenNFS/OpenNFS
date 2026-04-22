#include "../../src/Audio/NFS4/MusicSelection.h"
#ifdef _WIN32
#define MUSIC_EXPORT extern "C" __declspec(dllexport)
#else
#define MUSIC_EXPORT extern "C"
#endif
MUSIC_EXPORT unsigned nextMusicRandom(unsigned *state) {
    OpenNFS::NFS4::MusicRandom random;
    for (unsigned i=0; i<6; ++i) random.state[i]=state[i];
    auto const result=random.Next();
    for (unsigned i=0; i<6; ++i) state[i]=random.state[i];
    return result;
}
