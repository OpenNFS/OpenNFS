#pragma once

#include "AudioOutput.h"
#include "SampleVoice.h"
#include <array>
#include <atomic>
#include <optional>

namespace OpenNFS {
    // Host playback for finite effects/speech. Decode once on the loading
    // thread; Play has one producer and Render has one audio-thread consumer.
    // Game-specific bank selection and event scheduling remain with the caller.
    class OneShotBank final : public AudioSource {
      public:
        static constexpr unsigned OutputRate = 44100;
        explicit OneShotBank(LibOpenNFS::Shared::EaSoundBank const &bank) {
            m_samples.reserve(bank.Sounds().size());
            for (std::size_t slot = 0; slot < bank.Sounds().size(); ++slot) {
                if (bank.Sounds()[slot].empty()) m_samples.emplace_back();
                else m_samples.emplace_back(std::in_place, bank.Sounds()[slot].front().format, bank.Decode(slot));
            }
        }
        [[nodiscard]] bool Play(unsigned slot, float gain = 1.f) noexcept {
            return PlayStereo(slot, gain, gain);
        }
        [[nodiscard]] bool PlayStereo(unsigned slot, float leftGain, float rightGain) noexcept {
            auto valid = [](float gain) { return std::isfinite(gain) && gain >= 0.f && gain <= 1.f; };
            if (slot >= m_samples.size() || !m_samples[slot] || !valid(leftGain) || !valid(rightGain)) return false;
            auto const write = m_write.load(std::memory_order_relaxed);
            if (write - m_read.load(std::memory_order_acquire) == QueueSize) return false;
            m_queue[write % QueueSize] = {slot, leftGain, rightGain};
            m_write.store(write + 1, std::memory_order_release);
            return true;
        }
        void Render(std::span<float> stereo) noexcept override {
            std::fill(stereo.begin(), stereo.end(), 0.f);
            auto read = m_read.load(std::memory_order_relaxed);
            auto const end = m_write.load(std::memory_order_acquire);
            while (read != end) {
                auto const command = m_queue[read % QueueSize];
                auto voice = std::find_if(m_voices.begin(), m_voices.end(), [](Voice const &v) { return !v.sample.Playing(); });
                if (voice == m_voices.end()) {
                    voice = std::min_element(m_voices.begin(), m_voices.end(), [](Voice const &a, Voice const &b) {
                        return a.sequence < b.sequence;
                    });
                }
                voice->sample.Start(*m_samples[command.slot]);
                voice->leftGain = command.leftGain;
                voice->rightGain = command.rightGain;
                voice->sequence = read;
                m_read.store(++read, std::memory_order_release);
            }
            for (auto &voice : m_voices) voice.sample.Mix(stereo, OutputRate, 4096, voice.leftGain, voice.rightGain);
        }
      private:
        static constexpr unsigned QueueSize = 32, VoiceCount = 8;
        struct Command { unsigned slot{}; float leftGain{}, rightGain{}; };
        struct Voice { SampleVoice sample; float leftGain{}, rightGain{}; std::uint64_t sequence{}; };
        std::vector<std::optional<PcmSample>> m_samples;
        std::array<Command, QueueSize> m_queue;
        std::array<Voice, VoiceCount> m_voices;
        std::atomic<std::uint64_t> m_read{}, m_write{};
    };
}
