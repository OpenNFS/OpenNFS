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
#include "../../src/Audio/NFS4/TrackEmitter.h"
#include "../../src/Audio/NFS4/TrackListener.h"
#include "../../src/Audio/NFS4/TrackEmitterTraversal.h"
#include "../../src/Audio/NFS4/TrackAmbience.h"
#include "../../src/Audio/NFS4/VoiceChannel.h"
#include "../../src/Audio/NFS4/VoiceStart.h"
#include "../../src/Audio/NFS4/VoiceOwnership.h"
#include "../../src/Audio/NFS4/VoiceAllocation.h"
#include "../../src/Audio/NFS4/VoiceGroups.h"
#include "../../src/Audio/NFS4/BankVariants.h"
#include "../../src/Audio/NFS4/SoundRandom.h"
#include "../../src/Audio/NFS4/VoiceInitialization.h"
#include "../../src/Audio/NFS4/BankParameters.h"
#include <vector>

extern "C" __declspec(dllexport) void bankParameters(int const *events, int eventCount, int variants, unsigned *state, int *output) {
    using namespace OpenNFS::NFS4;
    MusicRandom random;
    std::copy_n(state, 6, random.state.begin());
    BankParameters parameters;
    int next = 0;
    for (int variant = 0; variant < variants; ++variant) {
        parameters.BeginVariant();
        while (next < eventCount && events[next * 3] == variant) {
            parameters.Apply(unsigned(events[next * 3 + 1]), events[next * 3 + 2], random);
            ++next;
        }
        std::copy_n(parameters.values.begin(), 38, output + variant * 39);
        output[variant * 39 + 38] = parameters.noteDetune;
    }
    std::copy_n(random.state.begin(), 6, state);
}

extern "C" __declspec(dllexport) void voiceInitialization(int const *properties, int const *input, unsigned *state, int *output) {
    using namespace OpenNFS::NFS4;
    VoiceInitializationParameters parameters{properties[12], properties[13], properties[37], properties[7], properties[16],
        properties[17], properties[10], properties[14], properties[15], properties[36] != 0, properties[31] != 0,
        properties[35] != 0, static_cast<unsigned>(properties[30]), static_cast<unsigned>(properties[33])};
    MusicRandom random;
    std::copy_n(state, 6, random.state.begin());
    int const pan = PrepareVoicePan(parameters, random);
    if (input[4]) {
        auto const result = InitializeVoiceControls(parameters, pan, input[0], input[1], input[2], input[3], random);
        int const values[]{result.basePan, result.pan, result.baseCents, result.bankVolume, result.pitchDepth,
                           int(result.volumePhase), int(result.pitchPhase)};
        std::copy_n(values, 7, output);
    }
    std::copy_n(random.state.begin(), 6, state);
}

extern "C" __declspec(dllexport) int soundRandomOffset(int range, unsigned *state) {
    OpenNFS::NFS4::MusicRandom random;
    std::copy_n(state, 6, random.state.begin());
    int const result = OpenNFS::NFS4::RandomSoundOffset(range, random);
    std::copy_n(random.state.begin(), 6, state);
    return result;
}

extern "C" __declspec(dllexport) int bankVariants(int const *ranges, int count, int note, int velocity, int failVariant,
                                                  int *group, int *output, int *events) {
    using namespace OpenNFS::NFS4;
    std::vector<BankVariantRange> variants;
    for (int i = 0; i < count; ++i)
        variants.push_back({ranges[i * 4], ranges[i * 4 + 1], ranges[i * 4 + 2], ranges[i * 4 + 3]});
    VoiceAllocationSlots voices;
    struct Backend {
        VoiceAllocationSlots &voices; int failVariant; int *events;
        void Prepare(unsigned) {}
        int Start(unsigned i) {
            events[++events[0]] = int(i);
            if (int(i) == failVariant) return -9;
            voices[i].handle = 32 + int(i); voices[i].status = 1;
            return voices[i].handle;
        }
        void Stop(int handle) { events[++events[0]] = -handle; }
    } backend{voices, failVariant, events};
    events[0] = 0;
    auto previous = static_cast<std::uint8_t>(*group);
    int const result = StartBankVariants(variants, std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(note)),
        std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(velocity)), voices, previous, backend);
    *group = previous;
    for (unsigned i = 0; i < voices.size(); ++i) {
        output[i * 4] = voices[i].handle; output[i * 4 + 1] = voices[i].status;
        output[i * 4 + 2] = voices[i].group; output[i * 4 + 3] = voices[i].groupTail;
    }
    return result;
}

extern "C" __declspec(dllexport) int voiceGroup(int *data, int operation, int slot, unsigned clock, int previous) {
    using namespace OpenNFS::NFS4;
    VoiceAllocationSlots voices;
    for (unsigned i = 0; i < voices.size(); ++i) {
        auto &voice = voices[i];
        voice.handle = data[i * 5]; voice.status = static_cast<std::uint8_t>(data[i * 5 + 1]);
        voice.group = static_cast<std::uint8_t>(data[i * 5 + 2]); voice.groupTail = static_cast<std::uint8_t>(data[i * 5 + 3]);
        voice.timestamp = static_cast<unsigned>(data[i * 5 + 4]);
    }
    auto group = static_cast<std::uint8_t>(previous);
    if (operation) CompleteVoiceSlot(voices, unsigned(slot), clock);
    else NextVoiceGroup(voices, group);
    for (unsigned i = 0; i < voices.size(); ++i) {
        data[i * 5 + 1] = voices[i].status;
        data[i * 5 + 4] = std::bit_cast<int>(voices[i].timestamp);
    }
    return group;
}

extern "C" __declspec(dllexport) int voiceAllocation(int *data, unsigned mask, int count, int limit, int priority,
                                                       unsigned clock, unsigned *generation, int *handle, int failCall, int *events) {
    using namespace OpenNFS::NFS4;
    VoiceAllocationSlots slots;
    for (unsigned i = 0; i < slots.size(); ++i) {
        auto &slot = slots[i]; auto const *input = data + i * 10;
        slot.handle = input[0]; slot.status = static_cast<std::uint8_t>(input[1]);
        slot.group = static_cast<std::uint8_t>(input[2]); slot.timestamp = static_cast<unsigned>(input[3]);
        slot.priority = static_cast<std::uint8_t>(input[4]); slot.ownerSlot = static_cast<std::uint8_t>(input[5]);
        for (unsigned j = 0; j < 4; ++j) slot.children[j] = static_cast<std::uint8_t>(input[6 + j]);
    }
    struct Backend {
        int *events; int failCall;
        bool StopAndConfirm(int handle) {
            events[++events[0]] = handle;
            return events[0] != failCall;
        }
    } backend{events, failCall};
    events[0] = 0;
    int const result = AllocateVoiceSlots(slots, mask, count, limit, static_cast<std::uint8_t>(priority), clock,
                                         *generation, *handle, backend);
    for (unsigned i = 0; i < slots.size(); ++i) {
        auto const &slot = slots[i]; auto *output = data + i * 10;
        output[0] = slot.handle; output[1] = slot.status; output[2] = slot.group;
        output[3] = std::bit_cast<int>(slot.timestamp); output[4] = slot.priority; output[5] = slot.ownerSlot;
        for (unsigned j = 0; j < 4; ++j) output[6 + j] = slot.children[j];
    }
    return result;
}

extern "C" __declspec(dllexport) int voiceOwnership(int *data, int handle, int enabled, int fade, int target, int ticks, int *visited) {
    using namespace OpenNFS::NFS4;
    VoiceOwners owners;
    for (unsigned i = 0; i < owners.size(); ++i)
        owners[i] = {data[i * 6], static_cast<std::uint8_t>(data[i * 6 + 1]), static_cast<std::uint8_t>(data[i * 6 + 2])};
    visited[0] = 0;
    return VisitVoiceGroup(owners, handle, enabled != 0, [&](unsigned i) {
        visited[1 + visited[0]++] = int(i);
        if (fade) {
            VoiceEnvelope envelope;
            envelope.volume = data[i * 6 + 3];
            RampVoiceVolume(envelope, target, ticks);
            data[i * 6 + 4] = envelope.volumeTarget;
            data[i * 6 + 5] = envelope.volumeStep;
        }
    });
}

extern "C" __declspec(dllexport) void voiceStart(int const *input, int *output) {
    struct Backend {
        int *output;
        int result;
        int Start(OpenNFS::NFS4::BankVoiceStart const &request) {
            output[2] = 1;
            int const controls[]{request.slot, request.bank, request.note, request.volume, request.pitch, request.rate, request.pan};
            std::copy_n(controls, 7, output + 3);
            return result;
        }
    } backend{output, input[9]};
    output[2] = 0;
    auto const result = OpenNFS::NFS4::StartBankVoice(input[0] != 0, input[1], input[2], input[3], input[4],
                                                   input[5], input[6], input[7], input[8], backend);
    output[0] = result.handle;
    output[1] = result.accountingAdjustment;
}

extern "C" __declspec(dllexport) int voiceChannel(int *state, int const *input, int *events) {
    struct Backend {
        int *events;
        int next{}, result;
        void Record(int type, int a = 0, int b = 0, int c = 0, int d = 0, int e = 0) {
            int const values[]{type, a, b, c, d, e};
            std::copy_n(values, 6, events + 1 + next++ * 6);
        }
        int Start(OpenNFS::NFS4::VoiceDispatch const &request) {
            Record(0, request.bank, request.slot, request.pitch, request.volume, request.pan);
            return result;
        }
        void Stop(int handle) { Record(1, handle); }
        void Release(int handle) { Record(2, handle); }
        void SetVolume(int handle, int value) { Record(3, handle, value); }
        void SetPitch(int handle, int value) { Record(4, handle, value); }
        void SetPan(int handle, int value) { Record(5, handle, value); }
    } backend{events, 0, input[16]};
    OpenNFS::NFS4::VoiceChannel channel{state[0], state[1]};
    OpenNFS::NFS4::VoiceMixSettings mix{input[7], input[8], input[9], input[10], input[11], input[12], input[13], input[14] != 0, input[15] != 0};
    int const adjustment = input[5] ? OpenNFS::NFS4::ReleaseVoiceChannel(channel, input[6] != 0, backend) :
        OpenNFS::NFS4::DispatchVoiceChannel(channel, input[0], input[1], input[2], input[3], input[4], mix, backend);
    state[0] = channel.handle; state[1] = channel.selector;
    events[0] = backend.next;
    return adjustment;
}

extern "C" __declspec(dllexport) int trackAmbience(short const *neighbours, unsigned const *counts, int const *sources,
                                                   unsigned blocks, float const *listener, int const *settings,
                                                   unsigned frame, int *phase, unsigned *randomState, int *requests) {
    using namespace OpenNFS::NFS4;
    std::vector<StaticTrackEmitter> emitters;
    for (unsigned i = 0; i < blocks; ++i)
        emitters.push_back({{sources[i * 4], sources[i * 4 + 1], sources[i * 4 + 2]}, static_cast<unsigned>(sources[i * 4 + 3])});
    TrackAmbienceView view{{listener[0], listener[1], listener[2]}, {listener[3], listener[4], listener[5]},
                           {listener[6], listener[7], listener[8]}, settings[0], settings[1], settings[2] != 0,
                           settings[3] != 0, settings[4] != 0, settings[5] != 0};
    TrackAmbienceState state{*phase};
    MusicRandom random;
    std::copy_n(randomState, 6, random.state.begin());
    int next = 0;
    auto const result = AdvanceTrackAmbience({neighbours, 300}, {counts, blocks}, emitters, view, frame, state, random,
        [&](TrackVoiceControls const &voice) {
            int const data[]{voice.channel, voice.slot, voice.pitch, voice.volume, voice.pan};
            std::copy_n(data, 5, requests + 1 + next * 5);
            ++next;
        });
    requests[0] = next;
    *phase = state.intermittentPhase;
    std::copy(random.state.begin(), random.state.end(), randomState);
    return result.stopChannel;
}

extern "C" __declspec(dllexport) int trackTraversal(short const *neighbours, unsigned const *counts,
                                                    int const *returns, unsigned blocks, int skip, int player, int *visited) {
    int next = 0;
    auto const result = OpenNFS::NFS4::TraverseTrackEmitters({neighbours, 300}, {counts, blocks}, skip != 0, player,
        [&](unsigned block, bool selected) {
            visited[1 + next * 2] = static_cast<int>(block);
            visited[2 + next * 2] = selected;
            ++next;
            return returns[block] != 0;
        });
    visited[0] = next;
    return result.stopChannel;
}

extern "C" __declspec(dllexport) void trackListener(float const *listener, int const *source, int *output) {
    auto const controls = OpenNFS::NFS4::PrepareTrackListener(
        {listener[0], listener[1], listener[2]}, {listener[3], listener[4], listener[5]},
        {listener[6], listener[7], listener[8]}, {source[0], source[1], source[2]});
    output[0] = controls.distanceQ16; output[1] = controls.lateralQ16; output[2] = controls.forwardQ16;
}

extern "C" __declspec(dllexport) void trackEmitter(unsigned type, int distance, int lateral, int forward,
                                                   unsigned frame, int phase, int selected, int mirrored, int *output) {
    auto const request = OpenNFS::NFS4::PrepareTrackEmitter(type, distance, lateral, forward, frame, phase, selected != 0, mirrored != 0);
    output[0] = request.play; output[1] = request.loopSelected; output[2] = request.randomizePhase;
    output[3] = request.channel; output[4] = request.slot; output[5] = request.volume; output[6] = request.pan;
}

extern "C" __declspec(dllexport) void trackVoice(int const *input, unsigned *randomState, int *output) {
    OpenNFS::NFS4::MusicRandom random;
    std::copy_n(randomState, 6, random.state.begin());
    auto const voice = OpenNFS::NFS4::PrepareTrackVoice(input[0], input[1], input[2], input[3], input[4], input[5],
                                                       input[6], input[7] != 0, input[8] != 0, input[9], random);
    output[0] = voice.play; output[1] = voice.channel; output[2] = voice.slot;
    output[3] = voice.pitch; output[4] = voice.volume; output[5] = voice.pan;
    std::copy(random.state.begin(), random.state.end(), randomState);
}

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
