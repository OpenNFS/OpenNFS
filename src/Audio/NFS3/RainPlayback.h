#pragma once

#include "RainSound.h"
#include "../OneShotBank.h"

namespace OpenNFS::NFS3 {
    // The original 00415210 starts rain.bnk slot 4 for the continuous bed.
    // Effects remain finite voices; only this sample honors the bank loop.
    class RainPlayback final : public AudioSource {
      public:
        static constexpr unsigned OutputRate = OneShotBank::OutputRate;
        explicit RainPlayback(LibOpenNFS::Shared::EaSoundBank const &bank)
            : m_impacts(bank), m_ambience(PcmSample::FromBank(bank, 4)) {
            if (!m_ambience.LoopEnd()) throw std::runtime_error("Rain ambience bank slot has no loop");
        }
        void SetIntensity(int percent) noexcept { m_intensity.store(std::clamp(percent,0,100),std::memory_order_relaxed); }
        bool PlayImpact(unsigned sample, unsigned volume, std::uint16_t pan) noexcept {
            if (sample>=4 || volume>127) return false;
            auto const gains=RainSoundGains(volume,pan);
            return m_impacts.PlayStereo(sample,gains[0],gains[1]);
        }
        void Render(std::span<float> stereo) noexcept override {
            m_impacts.Render(stereo);
            int const intensity=m_intensity.load(std::memory_order_relaxed);
            if (!intensity) { m_loop.Stop(); return; }
            bool const starting=!m_loop.Playing();
            if (starting) m_loop.Start(m_ambience);
            // 00415210/004182b0 use distinct start and ongoing level scales.
            // Device interpolation/pan law and stop ramps remain host choices.
            int const level=starting ? (127*55*(127*intensity/100))>>14 : ((127*63*intensity/100)>>7);
            float const gain=static_cast<float>(level)/127.f;
            m_loop.Mix(stereo,OutputRate,4096,gain*.5f,gain*.5f);
        }
      private:
        OneShotBank m_impacts;
        PcmSample m_ambience;
        SampleVoice m_loop;
        std::atomic<int> m_intensity{};
    };
}
