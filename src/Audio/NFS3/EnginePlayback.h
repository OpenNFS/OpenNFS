#pragma once
#include "../AudioOutput.h"
#include "../NFS4/BankSampleVoice.h"
#include "../NFS4/MiddlewareClock.h"
#include "EngineBlend.h"
#include "EnginePitch.h"
#include "NearbyEngine.h"
#include <memory>
#include <vector>
#include <atomic>
#include <cmath>
#include <filesystem>

namespace OpenNFS::NFS3 {
    // Player and nearby-racer presentation. Reuses the EA bank voice implementation housed
    // with HS audio; its complete equivalence to NFS3 middleware is not proven.
    // Controls are recovered; listener positioning and bank variant selection
    // remain approximations (centred listener, first variant at note 60).
    class EnginePlayback final : public AudioSource {
      public:
        static constexpr unsigned OutputRate = 44100;
        static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
        explicit EnginePlayback(std::filesystem::path const &path)
            : EnginePlayback(LibOpenNFS::Shared::EaSoundBank(path)) {}

        // Call only before starting the audio device. Failed banks leave a silent
        // slot so race indices remain stable.
        void AddNearby(std::filesystem::path const &path) {
            m_nearby.push_back(nullptr);
            m_nearby.back() = std::make_unique<NearbyEngine>(path);
        }
        void UpdateNearby(std::size_t index, int rpm, int redline, float distance, float lateral) noexcept {
            if (index < m_nearby.size() && m_nearby[index]) m_nearby[index]->Update(rpm, redline, distance, lateral);
        }
        void Update(int rpm, int redline, std::uint8_t throttle, std::uint16_t airborneTicks = 0) noexcept {
            // One coherent snapshot; no allocation or locks on the audio thread.
            auto const packed = std::uint64_t(std::clamp(rpm, 0, 65535)) |
                (std::uint64_t(std::clamp(redline, 1, 65535)) << 16) |
                (std::uint64_t(throttle) << 32) | (std::uint64_t(airborneTicks) << 40);
            m_input.store(packed, std::memory_order_relaxed);
        }
        void Render(std::span<float> stereo) noexcept override {
            std::fill(stereo.begin(), stereo.end(), 0.f);
            std::size_t offset = 0;
            while (offset < stereo.size() / 2) {
                if (m_untilControl <= 0) {
                    ApplyControls();
                    for (auto &engine : m_nearby) if (engine) engine->ApplyControls();
                    m_untilControl += OutputRate / 32.0;
                }
                if (!m_untilEnvelope) {
                    for (auto &voice : m_voices) voice.TickEnvelope();
                    for (auto &engine : m_nearby) if (engine) engine->TickEnvelope();
                    m_untilEnvelope = m_clock.NextFrames(OutputRate);
                }
                auto const frames = std::min({stereo.size() / 2 - offset,
                    static_cast<std::size_t>(std::ceil(m_untilControl)), std::size_t(m_untilEnvelope)});
                auto block = stereo.subspan(offset * 2, frames * 2);
                // Host mix headroom shared with the existing HS engine mixer.
                for (auto &voice : m_voices) voice.Mix(block, OutputRate, .2f);
                for (auto &engine : m_nearby) if (engine) engine->Mix(block, OutputRate, .08f);
                offset += frames;
                m_untilControl -= frames;
                m_untilEnvelope -= static_cast<unsigned>(frames);
            }
        }
      private:
        explicit EnginePlayback(LibOpenNFS::Shared::EaSoundBank const &bank)
            : m_samples{NFS4::BankSample::Load(bank, 0), NFS4::BankSample::Load(bank, 1)} {
            for (unsigned i = 0; i < 2; ++i) {
                if (!m_samples[i].pcm.LoopEnd()) throw std::runtime_error("Engine bank has no looping sample");
                m_voices[i].Start(m_samples[i], {0, 4096, 64, 0});
            }
        }
        void ApplyControls() noexcept {
            auto const packed = m_input.load(std::memory_order_relaxed);
            int const rpm = packed & 65535, redline = (packed >> 16) & 65535;
            if (!redline) return; // No simulation snapshot yet.
            auto const blend = AdvanceEngineBlend(m_throttle, static_cast<std::uint8_t>(packed >> 32));
            m_throttle = blend.control;
            // Standard headroom branch until driver-settings enum +0x1c is mapped.
            int const pitch = EnginePitchControl(EngineRpmControl(rpm, redline, 0, static_cast<std::uint16_t>(packed >> 40)), 65536);
            int const pitchGain = std::clamp((pitch + 40) * 127 / 128, 0, 127);
            std::array<unsigned, 2> const gains{blend.slot0, blend.slot1};
            for (unsigned i = 0; i < 2; ++i) {
                // Original near-listener branch: (65 + 50) * engineVolume * gain >> 14.
                int const gain = int(gains[i]) * pitchGain / 128;
                int const volume = 115 * 127 * gain / 16384;
                m_voices[i].SetControls({volume, 4096, static_cast<std::uint8_t>(pitch), 0});
            }
        }
        std::vector<std::unique_ptr<NearbyEngine>> m_nearby;
        std::array<NFS4::BankSample, 2> m_samples;
        std::array<NFS4::BankSampleVoice, 2> m_voices;
        std::atomic<std::uint64_t> m_input{};
        std::uint8_t m_throttle{};
        double m_untilControl{};
        NFS4::MiddlewareClock m_clock;
        unsigned m_untilEnvelope{};
    };
}
