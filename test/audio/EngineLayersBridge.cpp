#include "../../src/Audio/NFS4/EngineInput.h"
#include "../../src/Audio/NFS4/EngineLayers.h"

extern "C" __declspec(dllexport) int engineCurveIndex(int rpm, int idle, int redline, int alternate) {
    return OpenNFS::NFS4::EngineCurveIndex(rpm, idle, redline, alternate != 0);
}
extern "C" __declspec(dllexport) int smoothEngineThrottle(int current,int requested) {
    return OpenNFS::NFS4::SmoothEngineThrottle(current,static_cast<std::uint8_t>(requested));
}
#include "../../src/Audio/NFS4/PlaybackRate.h"

extern "C" __declspec(dllexport) int centsToPlaybackRate(int cents) {
    return OpenNFS::NFS4::CentsToPlaybackRate(cents);
}

extern "C" __declspec(dllexport) void playbackRate(int cached, int base, int depth, int pitch, int modulationDepth, int modulation,
                                                   int enabled, int multiplier, unsigned short *output) {
    auto const state = OpenNFS::NFS4::UpdatePlaybackRate(
        {static_cast<std::uint16_t>(cached), 0}, static_cast<std::int16_t>(base), static_cast<std::int16_t>(depth), pitch,
        static_cast<std::int16_t>(modulationDepth), modulation, enabled != 0, static_cast<std::uint16_t>(multiplier));
    output[0] = state.pitchRate;
    output[1] = state.playbackRate;
}

extern "C" __declspec(dllexport) void engineLayer(int slot, int curveVolume, int pitch, int masterVolume, int tableBlend,
                                                  int slotGroupBlend, int secondTable, int boosted, int *output) {
    LibOpenNFS::NFS4::EngineSoundLayer layer;
    layer.bankSlot = static_cast<std::int8_t>(slot);
    layer.volume[0] = static_cast<std::int8_t>(curveVolume);
    layer.pitch[0] = static_cast<std::uint8_t>(pitch);
    auto const target =
        OpenNFS::NFS4::EvaluateEngineLayer(layer, 0, masterVolume, tableBlend, slotGroupBlend, secondTable != 0, boosted != 0);
    output[0] = target.running;
    output[1] = target.volume;
    output[2] = target.pitch;
}

extern "C" __declspec(dllexport) int engineVolumeStep(int current, int target) {
    return OpenNFS::NFS4::AdvanceEngineVolume(current, target);
}
