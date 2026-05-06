#pragma once

#include "BankParameters.h"
#include "BankSampleVoice.h"
#include "BankVariants.h"
#include "VoiceInitialization.h"
#include "VoiceStart.h"

namespace OpenNFS::NFS4 {
    struct LoadedBankVariant {
        BankSample sample;
        std::vector<LibOpenNFS::Shared::EaAudioControlProperty> properties;
    };
    struct LoadedBankSlot {
        std::vector<LoadedBankVariant> variants;
        std::vector<BankVariantRange> ranges;
    };
    // Construct before starting the output callback. The pool only borrows
    // these immutable assets; their owner must outlive every bound voice.
    struct LoadedSoundBank {
        std::vector<LoadedBankSlot> slots;
        LoadedSoundBank() = default;
        explicit LoadedSoundBank(LibOpenNFS::Shared::EaSoundBank const &bank) {
            slots.resize(bank.Sounds().size());
            for (std::size_t slot = 0; slot < slots.size(); ++slot) {
                auto const &headers = bank.Sounds()[slot];
                for (std::size_t variant = 0; variant < headers.size(); ++variant) {
                    auto const &header = headers[variant];
                    auto const voices = header.SignedProperty(0x0b, 1);
                    if (voices < 1 || voices > 5) throw std::invalid_argument("Unsupported bank voice reservation count");
                    if ((header.SignedProperty(0x1f) && !header.SignedProperty(0x1e)) ||
                        (header.SignedProperty(0x23) && !header.SignedProperty(0x21)))
                        throw std::invalid_argument("Zero randomized bank modulation period");
                    slots[slot].ranges.push_back(BankVariantRange::Load(headers[variant]));
                    slots[slot].variants.push_back({BankSample::Load(bank, slot, variant), headers[variant].controlProperties});
                }
            }
        }
    };

    // Single-threaded playback state. The owner schedules commands and timer
    // ticks on its audio thread; no decoding/allocation takes place in Mix.
    class BankVoicePool {
      public:
        void Bind(unsigned handle, LoadedSoundBank const &bank) { m_banks.at(handle) = &bank; }
        VoiceAllocationSlots const &Slots() const { return m_slots; }
        bool Valid(int handle) const { return ResolveVoiceHandle(m_slots, handle) >= 0; }

        template <class Random>
        int Start(BankVoiceStart const &request, Random &random) {
            if (request.bank < 0) return -8;
            auto const *bank = m_banks[unsigned(request.bank)];
            if (!bank || request.slot < 0 || unsigned(request.slot) >= bank->slots.size()) return -8;
            auto const &slot = bank->slots[request.slot];
            struct Backend {
                BankVoicePool &pool;
                LoadedBankSlot const &slot;
                BankVoiceStart const &request;
                Random &random;
                BankParameters parameters;
                void Prepare(unsigned i) {
                    parameters.BeginVariant();
                    for (auto const &property : slot.variants[i].properties)
                        parameters.Apply(property.code, property.value, random);
                }
                int Start(unsigned i) { return pool.StartVariant(slot.variants[i], request, parameters, random); }
                void Stop(int handle) { pool.Stop(handle); }
            } backend{*this, slot, request, random, {}};
            return StartBankVariants(slot.ranges, std::bit_cast<std::int8_t>(request.note), 127, m_slots, m_group, backend);
        }
        int Stop(int handle) {
            return VisitVoiceGroup(m_slots, handle, true, [&](unsigned slot) {
                m_voices[slot].Stop();
                Complete(slot);
            });
        }
        bool StopAndConfirm(int handle) { Stop(handle); return !Valid(handle); }
        int Release(int handle) {
            return VisitVoiceGroup(m_slots, handle, true, [&](unsigned slot) { m_voices[slot].Release(); });
        }
        int SetVolume(int handle, int volume) {
            return VisitVoiceGroup(m_slots, handle, true, [&](unsigned slot) {
                m_controls[slot].volume = volume;
                m_voices[slot].SetVolume(volume);
            });
        }
        int SetPitch(int handle, int pitch) {
            return VisitVoiceGroup(m_slots, handle, true, [&](unsigned slot) {
                m_controls[slot].pitch = static_cast<std::uint8_t>(pitch);
                m_voices[slot].SetControls(m_controls[slot]);
            });
        }
        int SetPan(int handle, int pan) {
            return VisitVoiceGroup(m_slots, handle, true, [&](unsigned slot) {
                m_controls[slot].pan = static_cast<std::uint16_t>(pan);
                m_voices[slot].SetControls(m_controls[slot]);
            });
        }
        void Tick() {
            ++m_clock;
            for (unsigned i = 0; i < m_voices.size(); ++i) {
                if (!m_voices[i].Playing()) continue;
                m_voices[i].TickEnvelope();
                if (!m_voices[i].Playing()) Complete(i);
            }
        }
        void Mix(std::span<float> stereo, unsigned outputRate, float gain) {
            for (unsigned i = 0; i < m_voices.size(); ++i) {
                if (!m_voices[i].Playing()) continue;
                m_voices[i].Mix(stereo, outputRate, gain);
                if (!m_voices[i].Playing()) Complete(i);
            }
        }

      private:
        template <class Random>
        int StartVariant(LoadedBankVariant const &variant, BankVoiceStart const &request, BankParameters const &parameters, Random &random) {
            auto const &p = parameters.values;
            VoiceInitializationParameters initial{p[12],p[13],p[37],p[7],p[16],p[17],p[10],p[14],p[15],
                p[36]!=0,p[31]!=0,p[35]!=0,unsigned(p[30]),unsigned(p[33])};
            int const pan = PrepareVoicePan(initial, random);
            int handle = -9;
            int const index = AllocateVoiceSlots(m_slots, std::uint32_t(p[5]), p[11], MiddlewareVoiceCount,
                static_cast<std::uint8_t>(p[6]), m_clock, m_generation, handle, *this);
            if (index < 0) return index;
            auto const prepared = InitializeVoiceControls(initial, pan, std::bit_cast<std::int8_t>(request.note),
                                                          127, 64, parameters.noteDetune, random);
            m_controls[index] = {request.volume, request.rate, request.pitch, request.pan};
            m_reserved[index] = static_cast<unsigned>(p[11]);
            m_voices[index].StartPrepared(variant.sample, m_controls[index],
                {static_cast<std::int16_t>(prepared.baseCents), static_cast<std::int8_t>(prepared.bankVolume),
                 static_cast<std::uint8_t>(prepared.volumePhase), static_cast<std::uint8_t>(prepared.pitchPhase)});
            if (!m_voices[index].Playing()) { Complete(index); return -9; }
            return handle;
        }
        void Complete(unsigned slot) {
            // Host PCM renders interleaved channels as one voice; subordinate
            // middleware slots still participate in reservation and replacement.
            for (unsigned i = 1; i < m_reserved[slot]; ++i) {
                auto &child = m_slots[m_slots[slot].children[i - 1]];
                child.status = 0;
                child.timestamp = m_clock;
            }
            m_reserved[slot] = 0;
            CompleteVoiceSlot(m_slots, slot, m_clock);
        }
        std::array<LoadedSoundBank const *, 128> m_banks{};
        VoiceAllocationSlots m_slots;
        std::array<BankSampleVoice, MiddlewareVoiceCount> m_voices;
        std::array<BankVoiceControls, MiddlewareVoiceCount> m_controls;
        std::array<unsigned, MiddlewareVoiceCount> m_reserved{};
        std::uint32_t m_clock{}, m_generation{};
        std::uint8_t m_group{};
    };
}
