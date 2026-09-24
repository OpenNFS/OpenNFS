#pragma once

#include "AudioOutput.h"
#include "NFS4/BankSampleVoice.h"
#include "NFS4/MiddlewareClock.h"
#include <atomic>
#include <memory>

namespace OpenNFS {
    // A shared spatial tyre loop mixer. Simulation supplies a normalized slip
    // strength; the bank supplies the waveform, loop, pitch and envelope.
    class SkidPlayback final : public AudioSource {
      public:
        static constexpr unsigned OutputRate = 44100;
        static constexpr unsigned AsphaltSkidSlot = 40; // NFS3 00414d70: effect 5, surface 1/7/14.
        SkidPlayback(std::filesystem::path const &bank, std::size_t cars)
            : m_sample(NFS4::BankSample::Load(LibOpenNFS::Shared::EaSoundBank(bank), AsphaltSkidSlot)), m_count(cars),
              m_controls(std::make_unique<std::atomic<std::uint32_t>[]>(cars)), m_voices(cars), m_levels(cars) {
            if (!m_sample.pcm.LoopEnd())
                throw std::runtime_error("Skid sample has no loop");
            for (auto &voice : m_voices)
                voice.Start(m_sample, {0, 4096, 64, 0});
        }
        void Update(std::size_t car, float strength, float distance, float lateral) noexcept {
            if (car >= m_count)
                return;
            float const attenuation = std::clamp(1.f - distance / 65.f, 0.f, 1.f);
            unsigned const volume = static_cast<unsigned>(std::clamp(strength, 0.f, 1.f) * attenuation * attenuation * 127.f);
            // Bank pan is a signed circular direction, with zero in front.
            auto const pan = static_cast<std::uint16_t>(static_cast<int>(std::clamp(lateral, -1.f, 1.f) * 16384.f));
            m_controls[car].store(volume | (std::uint32_t(pan) << 16), std::memory_order_relaxed);
        }
        void Render(std::span<float> stereo) noexcept override {
            std::fill(stereo.begin(), stereo.end(), 0.f);
            std::size_t offset = 0;
            while (offset < stereo.size() / 2) {
                if (!m_untilEnvelope) {
                    for (auto &voice : m_voices)
                        voice.TickEnvelope();
                    m_untilEnvelope = m_clock.NextFrames(OutputRate);
                }
                auto const frames = std::min({stereo.size() / 2 - offset, std::size_t(m_untilEnvelope), std::size_t(64)});
                auto block = stereo.subspan(offset * 2, frames * 2);
                float const smoothing = 1.f - std::exp(-float(frames) / (OutputRate * .035f));
                for (std::size_t car = 0; car < m_count; ++car) {
                    auto const control = m_controls[car].load(std::memory_order_relaxed);
                    m_levels[car] += (float(control & 255) - m_levels[car]) * smoothing;
                    m_voices[car].SetControls({int(m_levels[car]), 4096, 64, static_cast<std::uint16_t>(control >> 16)});
                    m_voices[car].Mix(block, OutputRate, .18f);
                }
                offset += frames;
                m_untilEnvelope -= static_cast<unsigned>(frames);
            }
        }

      private:
        NFS4::BankSample m_sample;
        std::size_t m_count;
        std::unique_ptr<std::atomic<std::uint32_t>[]> m_controls;
        std::vector<NFS4::BankSampleVoice> m_voices;
        std::vector<float> m_levels;
        NFS4::MiddlewareClock m_clock;
        unsigned m_untilEnvelope{};
    };
} // namespace OpenNFS
