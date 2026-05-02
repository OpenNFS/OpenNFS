#include "../../src/Audio/NFS4/EngineInput.h"
#include "../../src/Audio/NFS4/EngineListener.h"
#include "../../src/Audio/NFS4/ListenerGeometry.h"
#include "../../src/Audio/NFS4/SpeakerLevels.h"
#include "../../src/Audio/NFS4/VoiceVolume.h"
#include "../../src/Audio/NFS4/VoiceEnvelope.h"
#include "../../src/Audio/NFS4/MiddlewareClock.h"
#include "../../src/Audio/NFS4/NearbyVoice.h"
#include "../../src/Audio/NFS4/VoiceDispatch.h"
#include "../../src/Audio/NFS4/StartingGridEngine.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include <vector>

extern "C" __declspec(dllexport) int startingGridEngine(int *data, unsigned *randomState, unsigned slot,
                                                       int redline, int tick, int startTick) {
    using namespace OpenNFS::NFS4;
    StartingGridEngine state{data[0], data[1], data[2], data[3], data[4], data[5], data[6]};
    MusicRandom random;
    std::copy_n(randomState, 6, random.state.begin());
    int const result = AdvanceStartingGridEngine(state, slot, redline, tick, startTick, random);
    int const updated[]{state.rpm, state.rpmStep, state.minimumRPM, state.maximumRPM, state.pauseTicks, state.revCount, state.settleTick};
    std::copy_n(updated, 7, data);
    std::copy(random.state.begin(), random.state.end(), randomState);
    return result;
}

extern "C" __declspec(dllexport) void voiceDispatch(int const *input, int *output) {
    OpenNFS::NFS4::VoiceMixSettings mix{input[7], input[8], input[9], input[10], input[11], input[12], input[13], input[14] != 0, input[15] != 0};
    auto const result = OpenNFS::NFS4::PrepareVoiceDispatch(input[0], input[1], input[2], input[3], input[4], input[5], input[6] != 0, mix);
    output[0] = result.bank; output[1] = result.slot; output[2] = result.pitch; output[3] = result.volume;
    output[4] = result.pan; output[5] = result.start; output[6] = result.stopPrevious; output[7] = result.retrigger;
}

extern "C" __declspec(dllexport) void nearbyVoice(int type, int distance, int pitch, int doppler, int speed, int alternate, int *output) {
    auto const controls = OpenNFS::NFS4::PrepareNearbyVoice(type, distance, pitch, doppler, speed, alternate != 0);
    output[0] = controls.volume; output[1] = controls.pitch; output[2] = controls.speedBlend;
}

extern "C" __declspec(dllexport) int nearbyEnginePitch(int rpm, int redline) {
    return OpenNFS::NFS4::NearbyEnginePitch(rpm, redline);
}

extern "C" __declspec(dllexport) void middlewareClock(unsigned rate, unsigned count, unsigned *output) {
    OpenNFS::NFS4::MiddlewareClock clock;
    for (unsigned i = 0; i < count; ++i) output[i] = clock.NextFrames(rate);
}

extern "C" __declspec(dllexport) void voiceEnvelope(int *data, int const *points) {
    using namespace OpenNFS::NFS4;
    VoiceEnvelope state{data[0], data[1], data[2], data[3], data[4], data[5],
        static_cast<std::int8_t>(data[6]), static_cast<std::int8_t>(data[7]),
        static_cast<std::uint8_t>(data[8]), static_cast<std::uint8_t>(data[9]),
        static_cast<std::uint8_t>(data[10]), static_cast<std::uint8_t>(data[11]), data[12] != 0, data[13] != 0};
    std::array<EnvelopePoint, 8> curve;
    for (unsigned i = 0; i < curve.size(); ++i) curve[i] = {points[i * 2], points[i * 2 + 1]};
    auto const update = AdvanceVoiceEnvelope(state, curve);
    data[0] = state.volumeStep; data[2] = state.volume; data[3] = state.amplitudeStep;
    data[4] = state.amplitude; data[5] = state.remainingTicks; data[7] = state.pointIndex;
    data[8] = state.volumePhase; data[10] = state.pitchPhase;
    data[14] = update.pitchChanged; data[15] = update.volumeChanged && !update.stopped; data[16] = update.stopped;
}

extern "C" __declspec(dllexport) int voiceVolume(int master, int volume, int bank, int amplitude, int modulation,
                                                int enabled, signed char const *curve) {
    return OpenNFS::NFS4::EvaluateVoiceVolume(static_cast<std::int8_t>(master), static_cast<std::int16_t>(volume),
        static_cast<std::int8_t>(bank), static_cast<std::int16_t>(amplitude),
        enabled ? std::optional<std::int8_t>(static_cast<std::int8_t>(modulation)) : std::nullopt,
        curve ? std::span<std::int8_t const>(curve, 128) : std::span<std::int8_t const>());
}

extern "C" __declspec(dllexport) void speakerLevels(int pan, int volume, int *output) {
    auto const levels = OpenNFS::NFS4::StereoSpeakerLevels(static_cast<std::uint16_t>(pan), static_cast<std::int8_t>(volume));
    output[0] = levels.left;
    output[1] = levels.right;
}

extern "C" __declspec(dllexport) int listenerAngle(int lateral, int forward) {
    return OpenNFS::NFS4::ListenerAngle(lateral, forward);
}
extern "C" __declspec(dllexport) void listenerMotion(float const *data, int flags, int *output) {
    using namespace OpenNFS::NFS4;
    AudioVector const listener{data[0], data[1], data[2]}, source{data[3], data[4], data[5]},
        forward{data[6], data[7], data[8]}, sourceVelocity{data[9], data[10], data[11]},
        listenerVelocity{data[12], data[13], data[14]};
    output[0] = ListenerDirectionProjection(listener, source, forward);
    output[1] = ListenerDoppler(listener, source, flags & 1 ? &sourceVelocity : nullptr, flags & 2 ? &listenerVelocity : nullptr);
}
extern "C" __declspec(dllexport) void listenerGeometry(float const *data, int mirrored, int *output) {
    using OpenNFS::NFS4::AudioVector;
    AudioVector const position{data[0], data[1], data[2]}, right{data[3], data[4], data[5]}, forward{data[6], data[7], data[8]},
        source{data[9], data[10], data[11]};
    output[0] = OpenNFS::NFS4::ListenerDistance(position, source);
    output[1] = OpenNFS::NFS4::ListenerPan(position, right, forward, source, mirrored != 0);
}

extern "C" __declspec(dllexport) void engineListener(int volume, int index, int throttle, int distance, int rate, int pan, int direction,
                                                     int split, int player, int *output) {
    auto const controls = OpenNFS::NFS4::PrepareEngineListener(volume, index, throttle, distance, rate, pan, direction, split != 0, player);
    output[0] = controls.masterVolume;
    output[1] = controls.tableBlend;
    output[2] = controls.curveIndex;
    output[3] = controls.rateMultiplier;
    output[4] = controls.distanceGain;
    output[5] = controls.pan;
    output[6] = controls.slotGroupBlend;
}
#include "../../src/Audio/NFS4/EngineLayers.h"
#include "../../src/Audio/NFS4/NearbyCars.h"

extern "C" __declspec(dllexport) void nearbyCars(int const *input, int count, unsigned followed, int mode,
                                                 unsigned capacity, int *output) {
    std::vector<OpenNFS::NFS4::NearbyCar> cars;
    for (int i = 0; i < count; ++i) {
        auto const *item = input + i * 5;
        cars.push_back({static_cast<unsigned>(item[0]), item[1], item[2] != 0, item[3] != 0, item[4] != 0});
    }
    auto const selected = OpenNFS::NFS4::SelectNearbyCars(cars, followed, mode, capacity);
    output[0] = static_cast<int>(selected.count);
    for (unsigned i = 0; i < capacity; ++i) {
        output[1 + i * 3] = static_cast<int>(selected.slots[i].id);
        output[2 + i * 3] = selected.slots[i].distance;
        output[3 + i * 3] = selected.slots[i].distanceSquared;
    }
}

extern "C" __declspec(dllexport) int engineCurveIndex(int rpm, int idle, int redline, int alternate) {
    return OpenNFS::NFS4::EngineCurveIndex(rpm, idle, redline, alternate != 0);
}
extern "C" __declspec(dllexport) int smoothEngineThrottle(int current, int requested) {
    return OpenNFS::NFS4::SmoothEngineThrottle(current, static_cast<std::uint8_t>(requested));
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
