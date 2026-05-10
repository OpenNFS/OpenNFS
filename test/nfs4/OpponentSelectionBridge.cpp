#include "../../src/Race/NFS4/OpponentSelection.h"
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif
EXPORT int eligibleOpponent(int index, int serial, unsigned flags, int mode, int players, int first, int second, int traffic) {
    return OpenNFS::NFS4::EligibleOpponent({index,serial,flags},{mode,players,first,second,traffic});
}
EXPORT unsigned selectOpponent(unsigned char *uses, unsigned count, unsigned char random) {
    return static_cast<unsigned>(OpenNFS::NFS4::SelectOpponent({uses,count},random));
}
