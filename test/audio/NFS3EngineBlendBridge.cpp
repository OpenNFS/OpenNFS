#include "../../src/Audio/NFS3/EngineBlend.h"
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif
EXPORT unsigned nfs3EngineBlend(unsigned previous, unsigned input) {
    auto const result = OpenNFS::NFS3::AdvanceEngineBlend(static_cast<std::uint8_t>(previous), static_cast<std::uint8_t>(input));
    return result.control | (unsigned(result.slot0) << 8) | (unsigned(result.slot1) << 16);
}

#include "../../src/Audio/NFS3/EnginePitch.h"
EXPORT int nfs3EngineRpm(int rpm, int redline, int inputType, unsigned airborne) {
    return OpenNFS::NFS3::EngineRpmControl(rpm, redline, inputType, static_cast<std::uint16_t>(airborne));
}
EXPORT int nfs3EnginePitch(int rpmControl, int rateMultiplier) {
    return OpenNFS::NFS3::EnginePitchControl(rpmControl, rateMultiplier);
}
