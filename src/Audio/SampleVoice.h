#pragma once

#include <Shared/Audio/EaSoundBank.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace OpenNFS {
    // Immutable once handed to the audio thread. Owners retain samples until
    // every voice using them has stopped and the output callback has finished.
    class PcmSample {
      public:
        PcmSample(LibOpenNFS::Shared::AudioFormat format, std::vector<std::int16_t> pcm, std::uint32_t loopStart = 0,
                  std::uint32_t loopEnd = 0)
            : m_format(format), m_pcm(std::move(pcm)), m_loopStart(loopStart), m_loopEnd(loopEnd) {
            if (!format.sampleRate || !format.sampleFrames || (format.channels != 1 && format.channels != 2) ||
                std::uint64_t(format.sampleFrames) * format.channels != m_pcm.size() ||
                (loopEnd && (loopStart >= loopEnd || loopEnd > format.sampleFrames)))
                throw std::invalid_argument("Invalid PCM sample format or loop");
        }
        static PcmSample FromBank(LibOpenNFS::Shared::EaSoundBank const &bank, std::size_t slot, std::size_t variant = 0) {
            auto pcm = bank.Decode(slot, variant);
            auto const &header = bank.Sounds().at(slot).at(variant);
            return {header.format, std::move(pcm), header.loopStart, header.loopEnd};
        }
        auto const &Format() const {
            return m_format;
        }
        std::uint32_t LoopStart() const {
            return m_loopStart;
        }
        std::uint32_t LoopEnd() const {
            return m_loopEnd;
        }
        float At(std::uint32_t frame, unsigned channel) const noexcept {
            constexpr float PcmScale = 1.f / 32768.f;
            return m_pcm[std::size_t(frame) * m_format.channels + (m_format.channels == 1 ? 0 : channel)] * PcmScale;
        }

      private:
        LibOpenNFS::Shared::AudioFormat m_format;
        std::vector<std::int16_t> m_pcm;
        std::uint32_t m_loopStart, m_loopEnd;
    };

    // Host sample rendering uses linear interpolation; the original DirectSound
    // mixer may produce different samples.
    // Only the audio thread accesses a voice; controls arrive via its owner.
    class SampleVoice {
      public:
        void Start(PcmSample const &sample) noexcept {
            m_sample = &sample;
            m_position = 0;
        }
        void Stop() noexcept {
            m_sample = nullptr;
        }
        bool Playing() const noexcept {
            return m_sample != nullptr;
        }
        double Position() const noexcept {
            return m_position;
        }

        void Mix(std::span<float> stereo, std::uint32_t outputRate, std::uint16_t playbackRate, float leftGain, float rightGain) noexcept {
            if (!m_sample || !outputRate || !std::isfinite(leftGain) || !std::isfinite(rightGain))
                return;
            constexpr double UnityPlaybackRate = 4096.0;
            auto const &format = m_sample->Format();
            auto const loopEnd = m_sample->LoopEnd();
            auto const end = loopEnd ? loopEnd : format.sampleFrames;
            double const step = double(format.sampleRate) * playbackRate / (double(outputRate) * UnityPlaybackRate);
            for (std::size_t frame = 0; frame < stereo.size() / 2; ++frame) {
                auto const first = static_cast<std::uint32_t>(m_position);
                auto second = first + 1;
                if (second >= end)
                    second = loopEnd ? m_sample->LoopStart() : first;
                float const fraction = static_cast<float>(m_position - first);
                auto interpolate = [&](unsigned channel) {
                    float const a = m_sample->At(first, channel);
                    return a + (m_sample->At(second, channel) - a) * fraction;
                };
                stereo[frame * 2] += interpolate(0) * leftGain;
                stereo[frame * 2 + 1] += interpolate(1) * rightGain;
                m_position += step;
                if (m_position >= end) {
                    if (!loopEnd) {
                        Stop();
                        break;
                    }
                    auto const start = m_sample->LoopStart();
                    m_position = start + std::fmod(m_position - end, double(end - start));
                }
            }
        }

      private:
        PcmSample const *m_sample = nullptr;
        double m_position = 0;
    };
} // namespace OpenNFS
