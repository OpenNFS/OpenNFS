#include "EnginePlayback.h"
#include "../AudioOutput.h"
#include "../SampleVoice.h"
#include "BankPitch.h"
#include "EngineInput.h"
#include "EngineLayers.h"
#include <atomic>
#include <optional>

namespace OpenNFS::NFS4 {
    struct EnginePlayback::Playback final : AudioSource {
        static constexpr unsigned LayerCount = 16, QueueSize = 64, OutputRate = 44100;
        struct Control {
            bool running{};
            int volume{};
            std::uint16_t rate{4096};
        };
        using Frame = std::array<Control, LayerCount>;
        std::array<LibOpenNFS::NFS4::EngineSoundTable, 2> tables;
        std::array<std::optional<PcmSample>, LayerCount> samples;
        std::array<BankPitch, LayerCount> pitches;
        std::array<float, LayerCount> bankGains{};
        Frame prepared{}, active{};
        std::array<SampleVoice, LayerCount> voices;
        std::array<Frame, QueueSize> queue;
        std::atomic<std::uint64_t> read{}, write{}, dropped{}, audibleFrames{};
        int smoothedThrottle{};
        double framesUntilUpdate{};
        std::unique_ptr<AudioOutput> output;

        static std::filesystem::path Select(std::filesystem::path const &car, std::filesystem::path const &fallback, char const *carName,
                                            char const *fallbackName) {
            auto const path = car / carName;
            return std::filesystem::is_regular_file(path) ? path : fallback / fallbackName;
        }
        Playback(std::filesystem::path const &car, std::filesystem::path const &fallback) {
            LibOpenNFS::Shared::EaSoundBank bank(Select(car, fallback, "careng.bnk", "engine.bnk"));
            tables[0] = LibOpenNFS::NFS4::LoadEngineSoundTable(Select(car, fallback, "careng.ctb", "engine.ctb"));
            tables[1] = LibOpenNFS::NFS4::LoadEngineSoundTable(Select(car, fallback, "careng.ltb", "engine.ltb"));
            for (unsigned i = 0; i < LayerCount; ++i) {
                int const slot = tables[i / 8].layers[i % 8].bankSlot;
                if (slot < 0)
                    continue;
                samples[i].emplace(PcmSample::FromBank(bank, slot));
                pitches[i] = BankPitch::Load(bank, slot);
                auto const volume = bank.Sounds()[slot][0].SignedProperty(0x0e, 127);
                bankGains[i] = std::clamp(volume, -128, 127) / 127.f;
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
            for (unsigned i = 0; i < LayerCount; ++i) {
                if (frame[i].running && !active[i].running && samples[i])
                    voices[i].Start(*samples[i]);
                if (!frame[i].running)
                    voices[i].Stop();
            }
            active = frame;
            read.store(next + 1, std::memory_order_release);
            return true;
        }
        void Render(std::span<float> stereo) noexcept override {
            std::fill(stereo.begin(), stereo.end(), 0.f);
            std::size_t offset = 0;
            while (offset < stereo.size() / 2) {
                if (framesUntilUpdate <= 0) {
                    if (!Consume())
                        framesUntilUpdate = stereo.size() / 2 - offset;
                    else
                        framesUntilUpdate += OutputRate / 32.0;
                }
                auto const count = std::min(stereo.size() / 2 - offset, static_cast<std::size_t>(std::ceil(framesUntilUpdate)));
                auto block = stereo.subspan(offset * 2, count * 2);
                for (unsigned i = 0; i < LayerCount; ++i) {
                    constexpr float OutputGain = .2f;
                    float const gain = OutputGain * bankGains[i] * active[i].volume / 127.f;
                    voices[i].Mix(block, OutputRate, active[i].rate, gain, gain);
                }
                offset += count;
                framesUntilUpdate -= count;
            }
            std::uint64_t audible = 0;
            for (std::size_t i = 0; i + 1 < stereo.size(); i += 2)
                if (stereo[i] != 0 || stereo[i + 1] != 0)
                    ++audible;
            audibleFrames.fetch_add(audible, std::memory_order_relaxed);
        }
        void Update(EngineAudioInput const &input) {
            auto const index = EngineCurveIndex(input.rpm, input.idleRPM, input.redlineRPM, input.alternateScale);
            smoothedThrottle = SmoothEngineThrottle(smoothedThrottle, input.throttle);
            int blend = smoothedThrottle >> 1;
            blend = std::min(127, blend + (blend >> 5));
            if (blend < 4)
                blend = 0;
            for (unsigned i = 0; i < LayerCount; ++i) {
                if (!samples[i])
                    continue;
                auto const target =
                    EvaluateEngineLayer(tables[i / 8].layers[i % 8], index, 127, blend, input.slotGroupBlend, i >= 8, input.boosted);
                auto &control = prepared[i];
                control.volume = target.running && control.running ? AdvanceEngineVolume(control.volume, target.volume) : 0;
                control.running = target.running;
                control.rate = pitches[i].Rate(60, target.pitch, 0, 4096).playbackRate;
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
} // namespace OpenNFS::NFS4
