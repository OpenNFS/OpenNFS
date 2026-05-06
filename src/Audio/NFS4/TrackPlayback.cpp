#include "TrackPlayback.h"
#include "../AudioOutput.h"
#include "BankVoicePool.h"
#include "MiddlewareClock.h"
#include "MusicSelection.h"
#include "VoiceChannel.h"
#include <atomic>

namespace OpenNFS::NFS4 {
    struct TrackPlayback::Playback final : AudioSource {
        static constexpr unsigned OutputRate = 44100, QueueSize = 64;
        struct Frame { unsigned block{}; TrackAmbienceView view; std::uint32_t frame{}; };
        TrackAmbienceScene scene;
        LoadedSoundBank bank;
        BankVoicePool pool;
        TrackAmbienceState ambience;
        MusicRandom random;
        VoiceMixSettings mix;
        std::array<VoiceChannel, 39> channels;
        std::array<Frame, QueueSize> queue;
        std::atomic<std::uint64_t> read{}, write{}, dropped{}, audible{}, requests{}, starts{}, failedStarts{};
        std::atomic<bool> failed{};
        MiddlewareClock clock;
        unsigned framesUntilTick{};
        int accounting{};
        std::unique_ptr<AudioOutput> output;

        Playback(TrackAmbienceScene data, std::filesystem::path const &path)
            : scene(std::move(data)), bank(LibOpenNFS::Shared::EaSoundBank(path)) {
            pool.Bind(3, bank);
            mix.effects = mix.trackEffects = 127;
            mix.stereo = true;
            mix.track = scene.originalTrack;
            output = std::make_unique<AudioOutput>(*this, OutputRate);
        }
        ~Playback() { output.reset(); }
        int Start(VoiceDispatch const &request) {
            struct Allocator {
                Playback &owner;
                int Start(BankVoiceStart const &voice) { return owner.pool.Start(voice, owner.random); }
            } allocator{*this};
            auto const result = StartBankVoice(true, request.bank, 3, request.slot, request.pitch, request.volume,
                                                request.pan, mix.effects, mix.trackEffects, allocator);
            accounting += result.accountingAdjustment;
            if (result.handle < 0) failedStarts.fetch_add(1, std::memory_order_relaxed);
            else starts.fetch_add(1, std::memory_order_relaxed);
            return result.handle;
        }
        void Stop(int handle) { pool.Stop(handle); }
        void Release(int handle) { pool.Release(handle); }
        void SetVolume(int handle, int value) { pool.SetVolume(handle, value); }
        void SetPitch(int handle, int value) { pool.SetPitch(handle, value); }
        void SetPan(int handle, int value) { pool.SetPan(handle, value); }
        void Consume() {
            auto next = read.load(std::memory_order_relaxed);
            auto const end = write.load(std::memory_order_acquire);
            while (next != end) {
                auto const &command = queue[next % QueueSize];
                auto const traversal = AdvanceTrackAmbience(scene.neighbours.at(command.block), scene.sourceCounts, scene.firstEmitters,
                    command.view, command.frame, ambience, random, [&](TrackVoiceControls const &voice) {
                        requests.fetch_add(1, std::memory_order_relaxed);
                        accounting += DispatchVoiceChannel(channels.at(voice.channel), voice.channel, voice.slot, voice.pitch,
                                                           voice.volume, voice.pan, mix, *this);
                    });
                if (traversal.stopChannel >= 0)
                    accounting += ReleaseVoiceChannel(channels.at(traversal.stopChannel), true, *this);
                read.store(++next, std::memory_order_release);
            }
        }
        void Render(std::span<float> stereo) noexcept override {
            std::fill(stereo.begin(), stereo.end(), 0.f);
            if (failed.load(std::memory_order_relaxed)) return;
            try {
                Consume();
                std::size_t offset = 0;
                while (offset < stereo.size() / 2) {
                    if (!framesUntilTick) {
                        pool.Tick();
                        framesUntilTick = clock.NextFrames(OutputRate);
                    }
                    auto const count = std::min(stereo.size() / 2 - offset, std::size_t(framesUntilTick));
                    pool.Mix(stereo.subspan(offset * 2, count * 2), OutputRate, .2f);
                    offset += count;
                    framesUntilTick -= unsigned(count);
                }
                std::uint64_t count = 0;
                for (std::size_t i = 0; i + 1 < stereo.size(); i += 2)
                    if (stereo[i] != 0 || stereo[i + 1] != 0) ++count;
                audible.fetch_add(count, std::memory_order_relaxed);
            } catch (...) {
                // Leave the callback silent; the race owner reports and closes it.
                std::fill(stereo.begin(), stereo.end(), 0.f);
                failed.store(true, std::memory_order_release);
            }
        }
    };
    TrackPlayback::TrackPlayback(TrackAmbienceScene scene, std::filesystem::path const &bank)
        : m_playback(std::make_unique<Playback>(std::move(scene), bank)) {}
    TrackPlayback::~TrackPlayback() = default;
    void TrackPlayback::Update(unsigned block, TrackAmbienceView const &view, std::uint32_t frame) {
        auto &p = *m_playback;
        if (block >= p.scene.neighbours.size()) throw std::out_of_range("Track audio camera block outside scene");
        auto const next = p.write.load(std::memory_order_relaxed);
        if (next - p.read.load(std::memory_order_acquire) == Playback::QueueSize) {
            p.dropped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        p.queue[next % Playback::QueueSize] = {block, view, frame};
        p.write.store(next + 1, std::memory_order_release);
    }
    TrackAudioStats TrackPlayback::Stats() const {
        auto const &p = *m_playback;
        return {p.audible.load(), p.requests.load(), p.starts.load(), p.failedStarts.load(), p.dropped.load(), p.failed.load()};
    }
}
