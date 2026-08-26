#pragma once
#include "../NFS4/BankSampleVoice.h"
#include "EnginePitch.h"
#include <atomic>
#include <cmath>
#include <filesystem>

namespace OpenNFS::NFS3 {
    // Opponent engines use distance attenuation and camera-relative pan.
    // Samples and voice ownership stay fixed during playback.
    class NearbyEngine {
      public:
        explicit NearbyEngine(std::filesystem::path const &path)
            : m_sample(NFS4::BankSample::Load(LibOpenNFS::Shared::EaSoundBank(path), 0)) {
            if (!m_sample.pcm.LoopEnd()) throw std::runtime_error("Opponent engine bank has no loop");
            m_voice.Start(m_sample, {0, 4096, 64, 0});
        }
        void Update(int rpm, int redline, float distance, float lateral) noexcept {
            constexpr float AudibleRadius = 75.f;
            constexpr float FullVolumeRadius = 5.f;
            float const gain = std::clamp((AudibleRadius - distance) / (AudibleRadius - FullVolumeRadius), 0.f, 1.f);
            int const pitch = EnginePitchControl(EngineRpmControl(std::max(rpm, 0), std::max(redline, 1), 0, 0), 65536);
            // The shared EA voice uses a full-turn angle, with zero at centre.
            auto const pan = static_cast<std::uint16_t>(static_cast<int>(std::asin(std::clamp(lateral, -1.f, 1.f)) * 65536.f / 6.283185307f));
            auto const volume = static_cast<unsigned>(gain * gain * 80.f);
            m_controls.store(volume | (std::uint32_t(pitch) << 8) | (std::uint32_t(pan) << 16), std::memory_order_relaxed);
        }
        void ApplyControls() noexcept {
            auto const controls = m_controls.load(std::memory_order_relaxed);
            m_voice.SetControls({int(controls & 255), 4096, static_cast<std::uint8_t>(controls >> 8), static_cast<std::uint16_t>(controls >> 16)});
        }
        void TickEnvelope() noexcept { m_voice.TickEnvelope(); }
        void Mix(std::span<float> output, unsigned rate, float gain) noexcept { m_voice.Mix(output, rate, gain); }
      private:
        NFS4::BankSample m_sample;
        NFS4::BankSampleVoice m_voice;
        std::atomic<std::uint32_t> m_controls{};
    };
}
