#include "StreamingMusic.h"
#include "AudioOutput.h"
#include "PcmQueue.h"
#include <Shared/Audio/EaAudioStream.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

namespace OpenNFS {
    struct StreamingMusic::Playback final : AudioSource {
        SegmentSelection selectNext;
        bool sequential{};
        std::size_t blockOffset{};
        std::unique_ptr<LibOpenNFS::Shared::EaAudioStream> stream;
        std::vector<std::int16_t> block;
        PcmQueue queue;
        std::atomic<bool> paused{};
        std::atomic<float> volume{0.35f};
        std::atomic<std::uint64_t> playedFrames{};
        mutable std::mutex errorMutex;
        std::string error;
        std::atomic<bool> stopping{};
        std::thread worker;
        std::unique_ptr<AudioOutput> output;

        ~Playback() {
            output.reset();
            stopping.store(true, std::memory_order_relaxed);
            if (worker.joinable()) worker.join();
        }

        void Render(std::span<float> stereo) noexcept override {
            if (paused.load(std::memory_order_relaxed)) { std::fill(stereo.begin(),stereo.end(),0.f); return; }
            playedFrames.fetch_add(queue.Read(stereo,volume.load(std::memory_order_relaxed)),std::memory_order_relaxed);
        }

        // Returns false when the ring is full. Called only by the producer.
        bool Fill() {
            // Interactive music should respond at the next section boundary,
            // without a whole ring of old intensity decisions queued ahead.
            auto const limit = sequential ? PcmQueue::CapacityFrames : std::size_t(stream->Format().sampleRate / 4);
            auto const buffered = queue.BufferedFrames();
            if (buffered >= limit) return false;
            if (blockOffset==block.size()) {
                blockOffset=0;
                if (!stream->ReadBlock(block)) {
                    auto const rate=stream->Format().sampleRate;
                    if (!sequential || !stream->NextSection()) {
                        auto const segment = selectNext();
                        stream = std::make_unique<LibOpenNFS::Shared::EaAudioStream>(segment.path, segment.offset);
                        sequential = segment.sequential;
                    }
                    if (stream->Format().sampleRate!=rate) throw std::runtime_error("Music playlist sample rates differ");
                    if (!stream->ReadBlock(block)) throw std::runtime_error("Empty music stream");
                }
            }
            auto const written=queue.Write(std::span(block).subspan(blockOffset, std::min(block.size() - blockOffset, (limit - buffered) * 2)));
            blockOffset+=written*2;
            return written!=0;
        }
    };

    StreamingMusic::StreamingMusic(std::vector<std::filesystem::path> playlist,float volume)
        : StreamingMusic([playlist=std::move(playlist),song=std::size_t{}]() mutable {
            if (playlist.empty()) throw std::runtime_error("Empty music playlist");
            auto path=playlist[song];
            song=(song+1)%playlist.size();
            return path;
        },volume) {}

    StreamingMusic::StreamingMusic(Selection selectNext,float volume)
        : StreamingMusic(SegmentSelection{[selectNext=std::move(selectNext)] {
            if (!selectNext) throw std::runtime_error("Missing music selection policy");
            return Segment{selectNext(), 0, true};
        }}, volume) {}

    StreamingMusic::StreamingMusic(SegmentSelection selectNext,float volume)
        : m_playback(std::make_unique<Playback>()) {
        if (!selectNext) throw std::runtime_error("Missing music selection policy");
        auto &p=*m_playback;
        p.selectNext=std::move(selectNext);
        auto const segment = p.selectNext();
        p.sequential = segment.sequential;
        p.stream=std::make_unique<LibOpenNFS::Shared::EaAudioStream>(segment.path, segment.offset);
        SetVolume(volume);
        while (p.Fill()) {} // Prime before the first device callback.
        p.output=std::make_unique<AudioOutput>(p,p.stream->Format().sampleRate,AudioOutput::Category::Music);
        p.worker=std::thread([&p] {
            try {
                while (!p.stopping.load(std::memory_order_relaxed)) {
                    if (!p.Fill()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
            } catch (std::exception const &exception) {
                std::lock_guard lock(p.errorMutex);
                p.error=exception.what();
            }
        });
    }

    StreamingMusic::~StreamingMusic()=default;
    void StreamingMusic::SetPaused(bool paused) { m_playback->paused.store(paused,std::memory_order_relaxed); }
    void StreamingMusic::SetVolume(float volume) {
        if (!std::isfinite(volume)) volume=0;
        m_playback->volume.store(std::clamp(volume,0.f,1.f),std::memory_order_relaxed);
    }
    std::string StreamingMusic::Error() const { std::lock_guard lock(m_playback->errorMutex); return m_playback->error; }
    std::uint64_t StreamingMusic::PlayedFrames() const { return m_playback->playedFrames.load(std::memory_order_relaxed); }
}
