#pragma once

#include "../SampleVoice.h"
#include "BankPitch.h"
#include "BankVolume.h"
#include "SpeakerLevels.h"
#include "VoiceOwnership.h"

namespace OpenNFS::NFS4 {
    // Loaded off the audio thread and shared by all voices using this variant.
    struct BankSample {
        PcmSample pcm;
        BankPitch pitch;
        BankVolume volume;

        static BankSample Load(LibOpenNFS::Shared::EaSoundBank const &bank, std::size_t slot, std::size_t variant = 0) {
            return {PcmSample::FromBank(bank, slot, variant), BankPitch::Load(bank, slot, variant),
                    BankVolume::Load(bank, slot, variant)};
        }
    };

    struct BankVoiceControls {
        int volume{};
        std::uint16_t rateMultiplier{4096};
        std::uint8_t pitch{64};
        std::uint16_t pan{};
    };

    // Supplied by the bank controller in original RNG call order. Keeping these
    // values explicit lets an audio callback consume prepared starts without
    // accessing or racing the simulation's random generator.
    struct BankVoiceInitialization {
        std::int16_t note{60}, randomPitch{}, noteDetune{};
        int randomVolume{}, noteVolume{127};
        std::uint8_t volumePhase{}, pitchPhase{};
    };

    struct PreparedBankVoice {
        std::int16_t baseCents{};
        std::int8_t bankVolume{127};
        std::uint8_t volumePhase{}, pitchPhase{};
    };

    // Audio-thread state shared by engine layers and general bank playback.
    // The owner retains the immutable sample until this voice has stopped.
    // Mixing remains the host's linear PCM renderer, not DirectSound parity.
    class BankSampleVoice {
      public:
        void Start(BankSample const &sample, BankVoiceControls const &controls,
                   BankVoiceInitialization const &initialization = {}) noexcept {
            try {
                PreparedBankVoice prepared;
                prepared.baseCents = sample.pitch.InitialCents(initialization.note, initialization.randomPitch, initialization.noteDetune);
                prepared.bankVolume = sample.volume.InitialLevel(initialization.randomVolume, initialization.noteVolume);
                prepared.volumePhase = sample.volume.randomModulationPhase ? initialization.volumePhase : 0;
                prepared.pitchPhase = sample.pitch.randomModulationPhase ? initialization.pitchPhase : 0;
                StartPrepared(sample, controls, prepared);
            } catch (...) {
                Stop();
            }
        }
        // The bank controller has already applied note scaling and random
        // offsets. Preserve that result across later control/envelope updates.
        void StartPrepared(BankSample const &sample, BankVoiceControls const &controls, PreparedBankVoice const &prepared) noexcept {
            m_sample = &sample;
            m_controls = controls;
            m_prepared = prepared;
            try {
                m_envelope = sample.volume.InitialEnvelope(static_cast<std::uint8_t>(controls.volume));
                m_envelope.volumePhase = prepared.volumePhase;
                if (m_envelope.volumeModulation && m_envelope.volumePhase >= sample.volume.modulationCurve.size())
                    throw std::out_of_range("Initial volume modulation phase outside curve");
                m_envelope.pitchModulation = !sample.pitch.modulationCurve.empty();
                m_envelope.pitchPeriod = static_cast<std::uint8_t>(sample.pitch.modulationCurve.size());
                m_envelope.pitchPhase = prepared.pitchPhase;
                if (m_envelope.pitchModulation && m_envelope.pitchPhase >= sample.pitch.modulationCurve.size())
                    throw std::out_of_range("Initial pitch modulation phase outside curve");
                m_voice.Start(sample.pcm);
                Refresh();
            } catch (...) {
                Stop();
            }
        }
        void Stop() noexcept { m_voice.Stop(); }
        void Release() noexcept {
            if (Playing()) RampVoiceVolume(m_envelope, ChannelReleaseVolume, ChannelReleaseTicks);
        }
        bool Playing() const noexcept { return m_voice.Playing(); }

        void SetVolume(int volume) noexcept {
            m_controls.volume = volume;
            m_envelope.volume = std::bit_cast<std::int32_t>(std::uint32_t(volume) << 16);
            m_envelope.volumeStep = 0;
            Refresh();
        }

        void SetControls(BankVoiceControls const &controls) noexcept {
            if (controls.volume != m_controls.volume) {
                m_envelope.volume = std::bit_cast<std::int32_t>(std::uint32_t(controls.volume) << 16);
                m_envelope.volumeStep = 0;
            }
            m_controls = controls;
            Refresh();
        }
        void TickEnvelope() noexcept {
            if (!Playing()) return;
            try {
                auto const update = AdvanceVoiceEnvelope(m_envelope, m_sample->volume.envelope);
                if (update.stopped) Stop();
                else if (update.volumeChanged || update.pitchChanged) Refresh();
            } catch (...) {
                Stop();
            }
        }
        void Mix(std::span<float> stereo, std::uint32_t outputRate, float gain) noexcept {
            auto const speakers = StereoSpeakerLevels(m_controls.pan, m_level);
            m_voice.Mix(stereo, outputRate, m_rate, gain * speakers.left / 127.f, gain * speakers.right / 127.f);
        }

      private:
        void Refresh() noexcept {
            if (!Playing()) return;
            try {
                m_level = m_sample->volume.LevelFromBase(m_envelope, m_prepared.bankVolume);
                m_rate = m_sample->pitch.RateFromBase(m_prepared.baseCents, m_controls.pitch, m_envelope.pitchPhase,
                                                     m_controls.rateMultiplier).playbackRate;
            } catch (...) {
                // Malformed asset controls must not unwind through the device.
                Stop();
            }
        }
        BankSample const *m_sample{};
        SampleVoice m_voice;
        BankVoiceControls m_controls;
        PreparedBankVoice m_prepared;
        VoiceEnvelope m_envelope;
        std::int8_t m_level{};
        std::uint16_t m_rate{};
    };
}
