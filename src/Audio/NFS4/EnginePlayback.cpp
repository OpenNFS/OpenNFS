#include "EnginePlayback.h"
#include "../AudioOutput.h"
#include "../SampleVoice.h"
#include "BankPitch.h"
#include "BankVolume.h"
#include "BankAssets.h"
#include "MiddlewareClock.h"
#include "SpeakerLevels.h"
#include "EngineInput.h"
#include "EngineLayers.h"
#include "EngineListener.h"
#include "NearbyVoice.h"
#include "VoiceDispatch.h"
#include <atomic>

namespace OpenNFS::NFS4 {
    struct EnginePlayback::Playback final : AudioSource {
        static constexpr unsigned LayerCount = 16, NearbyCount = 4, VoiceCount = LayerCount + NearbyCount;
        static constexpr unsigned QueueSize = 64, OutputRate = 44100;
        struct Control {
            bool running{};
            int volume{};
            std::uint16_t rateMultiplier{4096};
            std::uint8_t pitch{64};
            std::uint16_t pan{};
        };
        using Frame = std::array<Control, VoiceCount>;
        std::array<LibOpenNFS::NFS4::EngineSoundTable, 2> tables;
        std::array<std::shared_ptr<PcmSample const>, VoiceCount> samples;
        std::array<BankPitch, VoiceCount> pitches;
        std::array<BankVolume, VoiceCount> volumes;
        std::array<VoiceEnvelope, VoiceCount> envelopes, initialEnvelopes;
        std::array<std::uint16_t, VoiceCount> rates{};
        std::array<int, VoiceCount> levels{};
        Frame prepared{}, active{};
        std::array<SampleVoice, VoiceCount> voices;
        std::array<Frame, QueueSize> queue;
        std::atomic<std::uint64_t> read{}, write{}, dropped{}, audibleFrames{}, spatialFrames{};
        std::atomic<std::uint64_t> nearbyAudibleFrames{};
        int smoothedThrottle{};
        double framesUntilUpdate{};
        MiddlewareClock middlewareClock;
        std::uint32_t framesUntilEnvelope{};
        std::unique_ptr<AudioOutput> output;

        static std::filesystem::path Select(std::filesystem::path const &car, std::filesystem::path const &fallback, char const *carName,
                                            char const *fallbackName) {
            auto const path = car / carName;
            return std::filesystem::is_regular_file(path) ? path : fallback / fallbackName;
        }
        Playback(std::filesystem::path const &car, std::filesystem::path const &fallback) {
            LibOpenNFS::Shared::EaSoundBank bank(ResolveCarSoundBank(car, fallback, SoundBank::Player));
            tables[0] = LibOpenNFS::NFS4::LoadEngineSoundTable(Select(car, fallback, "careng.ctb", "engine.ctb"));
            tables[1] = LibOpenNFS::NFS4::LoadEngineSoundTable(Select(car, fallback, "careng.ltb", "engine.ltb"));
            for (unsigned i = 0; i < LayerCount; ++i) {
                int const slot = tables[i / 8].layers[i % 8].bankSlot;
                if (slot < 0)
                    continue;
                samples[i] = std::make_shared<PcmSample const>(PcmSample::FromBank(bank, slot));
                pitches[i] = BankPitch::Load(bank, slot);
                volumes[i] = BankVolume::Load(bank, slot);
            }
            // The original shares bank 1 across nearby racers. Current NFS4
            // races clone the selected car, so its ocareng bank is representative.
            LibOpenNFS::Shared::EaSoundBank opponents(ResolveCarSoundBank(car, fallback, SoundBank::OtherCars));
            auto const sample = std::make_shared<PcmSample const>(PcmSample::FromBank(opponents, 0));
            auto const pitch = BankPitch::Load(opponents, 0);
            auto const volume = BankVolume::Load(opponents, 0);
            for (unsigned i = LayerCount; i < VoiceCount; ++i) {
                samples[i] = sample;
                pitches[i] = pitch;
                volumes[i] = volume;
            }
            for (unsigned i = 0; i < VoiceCount; ++i) {
                if (!samples[i]) continue;
                initialEnvelopes[i] = volumes[i].InitialEnvelope(0);
                initialEnvelopes[i].pitchModulation = !pitches[i].modulationCurve.empty();
                initialEnvelopes[i].pitchPeriod = static_cast<std::uint8_t>(pitches[i].modulationCurve.size());
            }
            output = std::make_unique<AudioOutput>(*this, OutputRate);
        }
        ~Playback() {
            output.reset();
        }

        bool Consume() noexcept {
            auto const next = read.load(std::memory_order_relaxed);
            if (next == write.load(std::memory_order_acquire))
                return false;
            auto const frame = queue[next % QueueSize];
            for (unsigned i = 0; i < VoiceCount; ++i) {
                if (frame[i].running && !active[i].running && samples[i]) {
                    envelopes[i] = initialEnvelopes[i];
                    envelopes[i].volume = frame[i].volume << 16;
                    voices[i].Start(*samples[i]);
                }
                if (frame[i].volume != active[i].volume) {
                    envelopes[i].volume = frame[i].volume << 16;
                    envelopes[i].volumeStep = 0;
                }
                if (!frame[i].running)
                    voices[i].Stop();
            }
            active = frame;
            for (unsigned i = 0; i < VoiceCount; ++i)
                RefreshVoice(i);
            read.store(next + 1, std::memory_order_release);
            return true;
        }
        void RefreshVoice(unsigned i) noexcept {
            if (!voices[i].Playing()) return;
            try {
                levels[i] = volumes[i].Level(envelopes[i]);
                rates[i] = pitches[i].Rate(60, active[i].pitch, envelopes[i].pitchPhase, active[i].rateMultiplier).playbackRate;
            } catch (...) {
                // Invalid asset controls cannot unwind through the device callback.
                voices[i].Stop();
            }
        }
        void TickEnvelopes() noexcept {
            for (unsigned i = 0; i < VoiceCount; ++i) {
                if (!voices[i].Playing()) continue;
                try {
                    auto const update = AdvanceVoiceEnvelope(envelopes[i], volumes[i].envelope);
                    if (update.stopped) voices[i].Stop();
                    else if (update.volumeChanged || update.pitchChanged) RefreshVoice(i);
                } catch (...) {
                    voices[i].Stop();
                }
            }
        }
        void Render(std::span<float> stereo) noexcept override {
            std::fill(stereo.begin(), stereo.end(), 0.f);
            std::array<float, 1024> nearbyBuffer;
            std::uint64_t nearbyFrames = 0;
            std::size_t offset = 0;
            while (offset < stereo.size() / 2) {
                if (framesUntilUpdate <= 0) {
                    if (!Consume())
                        framesUntilUpdate = static_cast<double>(stereo.size() / 2 - offset);
                    else
                        framesUntilUpdate += OutputRate / 32.0;
                }
                if (!framesUntilEnvelope) {
                    TickEnvelopes();
                    framesUntilEnvelope = middlewareClock.NextFrames(OutputRate);
                }
                auto const count = std::min({stereo.size() / 2 - offset, static_cast<std::size_t>(std::ceil(framesUntilUpdate)),
                                             static_cast<std::size_t>(framesUntilEnvelope), nearbyBuffer.size() / 2});
                auto block = stereo.subspan(offset * 2, count * 2);
                auto nearbyBlock = std::span<float>(nearbyBuffer).first(count * 2);
                std::fill(nearbyBlock.begin(), nearbyBlock.end(), 0.f);
                for (unsigned i = 0; i < VoiceCount; ++i) {
                    constexpr float OutputGain = .2f;
                    auto const speakers = StereoSpeakerLevels(active[i].pan, static_cast<std::int8_t>(levels[i]));
                    voices[i].Mix(i < LayerCount ? block : nearbyBlock, OutputRate, rates[i], OutputGain * speakers.left / 127.f,
                                  OutputGain * speakers.right / 127.f);
                }
                for (std::size_t frame = 0; frame < count; ++frame) {
                    if (nearbyBlock[frame * 2] != 0 || nearbyBlock[frame * 2 + 1] != 0) ++nearbyFrames;
                    block[frame * 2] += nearbyBlock[frame * 2];
                    block[frame * 2 + 1] += nearbyBlock[frame * 2 + 1];
                }
                offset += count;
                framesUntilUpdate -= count;
                framesUntilEnvelope -= static_cast<std::uint32_t>(count);
            }
            std::uint64_t audible = 0, spatial = 0;
            for (std::size_t i = 0; i + 1 < stereo.size(); i += 2) {
                if (stereo[i] != 0 || stereo[i + 1] != 0)
                    ++audible;
                if (stereo[i] != stereo[i + 1]) ++spatial;
            }
            audibleFrames.fetch_add(audible, std::memory_order_relaxed);
            spatialFrames.fetch_add(spatial, std::memory_order_relaxed);
            nearbyAudibleFrames.fetch_add(nearbyFrames, std::memory_order_relaxed);
        }
        void Update(EngineAudioInput const &input) {
            auto const index = EngineCurveIndex(input.rpm, input.idleRPM, input.redlineRPM, input.alternateScale);
            smoothedThrottle = SmoothEngineThrottle(smoothedThrottle, input.throttle);
            auto const listener = PrepareEngineListener(127, index, smoothedThrottle >> 1, input.distanceControl, input.rateControl,
                                                        input.panControl, input.directionControl, input.splitScreen, input.playerIndex);
            for (unsigned i = 0; i < LayerCount; ++i) {
                if (!samples[i])
                    continue;
                auto const target = EvaluateEngineLayer(tables[i / 8].layers[i % 8], listener.curveIndex, listener.masterVolume,
                                                        listener.tableBlend, listener.slotGroupBlend, i >= 8, input.boosted);
                auto &control = prepared[i];
                control.volume = target.running && control.running ? AdvanceEngineVolume(control.volume, target.volume) : 0;
                control.running = target.running;
                control.pitch = target.pitch;
                control.rateMultiplier = listener.rateMultiplier;
                control.pan = static_cast<std::uint16_t>(listener.pan);
            }
            VoiceMixSettings mix;
            mix.effects = input.effectsVolume;
            mix.otherEngine = input.otherEngineVolume;
            mix.stereo = true;
            for (unsigned rank = 0; rank < NearbyCount; ++rank) {
                auto const &car = input.nearby[rank];
                auto &control = prepared[LayerCount + rank];
                auto const nearby = PrepareNearbyVoice(0, car.distanceSquared, car.pitch, car.doppler, 0, false);
                if (!car.active || car.doppler < 0 || !nearby.volume) {
                    control.running = false;
                    continue;
                }
                auto const dispatch = PrepareVoiceDispatch(4 + rank, 0, nearby.pitch, nearby.volume, car.pan,
                                                           control.running ? 0 : -1, control.running, mix);
                control.running = true;
                control.volume = dispatch.volume;
                control.pitch = static_cast<std::uint8_t>(dispatch.pitch);
                control.pan = static_cast<std::uint16_t>(dispatch.pan);
                control.rateMultiplier = 4096; // Doppler is already part of the pitch control.
            }
            auto const next = write.load(std::memory_order_relaxed);
            if (next - read.load(std::memory_order_acquire) == QueueSize) {
                dropped.fetch_add(1);
                return;
            }
            queue[next % QueueSize] = prepared;
            write.store(next + 1, std::memory_order_release);
        }
    };
    EnginePlayback::EnginePlayback(std::filesystem::path const &car, std::filesystem::path const &fallback)
        : m_playback(std::make_unique<Playback>(car, fallback)) {
    }
    EnginePlayback::~EnginePlayback() = default;
    void EnginePlayback::Update(EngineAudioInput const &input) {
        m_playback->Update(input);
    }
    std::uint64_t EnginePlayback::DroppedUpdates() const {
        return m_playback->dropped.load();
    }
    std::uint64_t EnginePlayback::AudibleFrames() const {
        return m_playback->audibleFrames.load();
    }
    std::uint64_t EnginePlayback::SpatialFrames() const {
        return m_playback->spatialFrames.load();
    }
    std::uint64_t EnginePlayback::NearbyAudibleFrames() const {
        return m_playback->nearbyAudibleFrames.load();
    }
} // namespace OpenNFS::NFS4
