#pragma once

#include "PlaybackRate.h"
#include <Shared/Audio/EaSoundBank.h>
#include <bit>
#include <stdexcept>
#include <vector>

namespace OpenNFS::NFS4 {
    // Original 00563c28 defaults and 00563dc8 voice initialization. Random
    // offsets and modulation phase are supplied by the controller, not generated
    // here, so playback does not own or perturb the race's shared random stream.
    struct BankPitch {
        std::int16_t rootNote = 60;
        std::int16_t baseCents = 0;
        std::int16_t pitchDepthCents = 0;
        std::int16_t modulationDepthCents = 0;
        std::int32_t randomPitchRange = 0;
        bool applyNoteDetune = false;
        bool randomModulationPhase = false;
        std::vector<std::uint8_t> pitchCurve;
        std::vector<std::uint8_t> modulationCurve;

        static std::int16_t WrapShort(std::int64_t value) {
            return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(value));
        }

        static BankPitch Load(LibOpenNFS::Shared::EaSoundBank const &bank, std::size_t slot, std::size_t variant = 0) {
            if (slot >= bank.Sounds().size() || variant >= bank.Sounds()[slot].size())
                throw std::runtime_error("Empty bank pitch slot");
            auto const &header = bank.Sounds()[slot][variant];
            BankPitch pitch;
            pitch.rootNote = WrapShort(header.SignedProperty(0x07, 60));
            pitch.baseCents = WrapShort(header.SignedProperty(0x10));
            pitch.pitchDepthCents = WrapShort(int(WrapShort(header.SignedProperty(0x0a))) * 100);
            pitch.modulationDepthCents = WrapShort(header.SignedProperty(0x22));
            pitch.randomPitchRange = header.SignedProperty(0x11);
            pitch.applyNoteDetune = header.SignedProperty(0x24) != 0;
            pitch.randomModulationPhase = header.SignedProperty(0x23) != 0;
            pitch.pitchCurve = bank.ControlData(slot, 0x17, 128, variant);
            auto const modulationLength = header.SignedProperty(0x21);
            if (modulationLength < 0 || modulationLength > 256)
                throw std::runtime_error("Unsupported bank pitch modulation length");
            if (header.encodedProperties.contains(0x20)) {
                if (modulationLength == 0)
                    throw std::runtime_error("Empty bank pitch modulation curve");
                pitch.modulationCurve = bank.ControlData(slot, 0x20, static_cast<std::size_t>(modulationLength), variant);
            }
            return pitch;
        }

        std::int16_t InitialCents(std::int16_t note, std::int16_t randomOffset = 0, std::int16_t noteDetune = 0) const {
            return WrapShort(int(baseCents) + (int(note) - rootNote) * 100 + (applyNoteDetune ? noteDetune : 0) +
                             (randomPitchRange ? randomOffset : 0));
        }
        PlaybackRateState RateFromBase(std::int16_t cents, std::uint8_t control, std::size_t modulationPhase,
                                       std::uint16_t multiplier) const {
            if (control >= 128 || (!modulationCurve.empty() && modulationPhase >= modulationCurve.size()))
                throw std::out_of_range("Bank pitch control outside curve");
            int const pitchValue = pitchCurve.empty() ? control : std::bit_cast<std::int8_t>(pitchCurve.at(control));
            int const modulation = modulationCurve.empty() ? 64 : std::bit_cast<std::int8_t>(modulationCurve[modulationPhase]);
            return UpdatePlaybackRate({}, cents, pitchDepthCents, pitchValue, modulationDepthCents, modulation, !modulationCurve.empty(),
                                      multiplier);
        }
        PlaybackRateState Rate(std::int16_t note, std::uint8_t control, std::size_t modulationPhase, std::uint16_t multiplier,
                               std::int16_t randomOffset = 0, std::int16_t noteDetune = 0) const {
            return RateFromBase(InitialCents(note, randomOffset, noteDetune), control, modulationPhase, multiplier);
        }
    };
} // namespace OpenNFS::NFS4
