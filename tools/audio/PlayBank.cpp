#include "../../src/Audio/AudioOutput.h"
#include "../../src/Audio/NFS4/BankPitch.h"
#include "../../src/Audio/SampleVoice.h"
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>

namespace OpenNFS::Tools::Audio {

    struct BankPlayback final : OpenNFS::AudioSource {
        static constexpr unsigned OutputRate = 44100;
        OpenNFS::PcmSample sample;
        OpenNFS::SampleVoice voice;
        std::atomic<std::uint16_t> rate{4096};
        std::atomic<std::uint64_t> frames{};
        std::atomic<std::uint64_t> nonzeroSamples{};
        std::atomic<bool> paused{};
        explicit BankPlayback(OpenNFS::PcmSample pcm) : sample(std::move(pcm)) {
            voice.Start(sample);
        }
        void Render(std::span<float> stereo) noexcept override {
            std::fill(stereo.begin(), stereo.end(), 0.f);
            if (paused.load(std::memory_order_relaxed))
                return;
            voice.Mix(stereo, OutputRate, rate.load(std::memory_order_relaxed), .08f, .08f);
            auto const audible = std::count_if(stereo.begin(), stereo.end(), [](float value) { return value != 0; });
            nonzeroSamples.fetch_add(audible, std::memory_order_relaxed);
            frames.fetch_add(stereo.size() / 2, std::memory_order_relaxed);
        }
    };

    int PlayBank(int argc, char **argv) {
        try {
            if (argc != 3)
                throw std::runtime_error("Usage: AudioTool play-bank bank.bnk slot");
            auto const slot = static_cast<std::size_t>(std::stoul(argv[2]));
            LibOpenNFS::Shared::EaSoundBank bank(argv[1]);
            auto const pitch = OpenNFS::NFS4::BankPitch::Load(bank, slot);
            BankPlayback source(OpenNFS::PcmSample::FromBank(bank, slot));
            source.rate = pitch.Rate(60, 64, 0, 4096).playbackRate;
            OpenNFS::AudioOutput device(source, BankPlayback::OutputRate);
            std::this_thread::sleep_for(std::chrono::seconds(1));
            source.rate = pitch.Rate(60, 96, 0, 4096).playbackRate;
            std::this_thread::sleep_for(std::chrono::seconds(1));
            source.paused = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            auto const before = source.frames.load();
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            if (source.frames.load() != before)
                throw std::runtime_error("Pause advanced bank sample playback");
            source.paused = false;
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            if (before < BankPlayback::OutputRate || source.frames.load() <= before || source.nonzeroSamples.load() == 0)
                throw std::runtime_error("Physical device did not consume or resume bank playback");
            std::cout << "Bank playback consumed " << source.frames.load() << " frames; pitch change and pause/resume completed\n";
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
