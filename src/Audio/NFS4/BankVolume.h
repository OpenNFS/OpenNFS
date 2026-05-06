#pragma once
#include "VoiceEnvelope.h"
#include "VoiceVolume.h"
#include <Shared/Audio/EaSoundBank.h>
#include <algorithm>
#include <vector>

namespace OpenNFS::NFS4 {
    // Property indices are the original 00564154 parameter-array indices.
    struct BankVolume {
        int baseVolume = 127, randomVolumeRange = 0, initialAmplitude = 127;
        bool randomModulationPhase = false;
        std::vector<EnvelopePoint> envelope{{std::numeric_limits<int>::max(), 127}};
        std::vector<std::int8_t> volumeCurve, modulationCurve;

        static BankVolume Load(LibOpenNFS::Shared::EaSoundBank const &bank, std::size_t slot, std::size_t variant = 0) {
            auto const &header = bank.Sounds().at(slot).at(variant);
            BankVolume result;
            result.baseVolume = header.SignedProperty(0x0e, 127);
            result.randomVolumeRange = header.SignedProperty(0x0f);
            result.initialAmplitude = header.SignedProperty(0x1c, 127);
            result.randomModulationPhase = header.SignedProperty(0x1f) != 0;
            auto const count = header.SignedProperty(0x09, 1);
            if (count < 1 || count > 127)
                throw std::runtime_error("Unsupported bank amplitude envelope count");
            auto const bytes = bank.ControlData(slot, 0x19, std::size_t(count) * 8, variant);
            if (!bytes.empty()) {
                result.envelope.clear();
                auto word = [&](std::size_t offset) {
                    std::uint32_t value = 0;
                    for (unsigned i = 0; i < 4; ++i) value |= std::uint32_t(bytes[offset + i]) << (i * 8);
                    return std::bit_cast<std::int32_t>(value);
                };
                for (int i = 0; i < count; ++i) {
                    auto const ticks = word(std::size_t(i) * 8);
                    if (!ticks) throw std::runtime_error("Zero-duration bank amplitude envelope point");
                    result.envelope.push_back({ticks, word(std::size_t(i) * 8 + 4)});
                }
            } else if (count != 1 || header.encodedProperties.contains(0x19)) {
                throw std::runtime_error("Missing bank amplitude envelope data");
            }
            auto signedCurve = [](std::vector<std::uint8_t> const &data) {
                std::vector<std::int8_t> result;
                for (auto value : data) result.push_back(std::bit_cast<std::int8_t>(value));
                return result;
            };
            result.volumeCurve = signedCurve(bank.ControlData(slot, 0x12, 128, variant));
            auto const period = header.SignedProperty(0x1e);
            if (header.encodedProperties.contains(0x1d)) {
                if (period < 1 || period > 256) throw std::runtime_error("Invalid bank volume modulation period");
                result.modulationCurve = signedCurve(bank.ControlData(slot, 0x1d, std::size_t(period), variant));
            }
            return result;
        }

        // Original 00563dc8 initial envelope state. Random values are supplied
        // by the owning controller to preserve the game's shared RNG ordering.
        VoiceEnvelope InitialEnvelope(std::uint8_t volume, std::uint8_t modulationPhase = 0) const {
            VoiceEnvelope state;
            state.volume = int(volume) << 16;
            state.amplitude = std::bit_cast<std::int32_t>(std::uint32_t(initialAmplitude) << 16);
            state.pointCount = static_cast<std::int8_t>(envelope.size());
            auto const &first = envelope.at(0);
            state.remainingTicks = first.ticks < 0 ? std::numeric_limits<int>::max() : first.ticks;
            if (!state.remainingTicks) throw std::runtime_error("Zero-duration initial amplitude envelope");
            auto const difference = std::bit_cast<std::int32_t>((std::uint32_t(first.target) << 16) - std::uint32_t(state.amplitude));
            state.amplitudeStep = difference / state.remainingTicks;
            state.volumeModulation = !modulationCurve.empty();
            state.volumePeriod = static_cast<std::uint8_t>(modulationCurve.size());
            state.volumePhase = randomModulationPhase ? modulationPhase : 0;
            if (state.volumeModulation && state.volumePhase >= modulationCurve.size())
                throw std::out_of_range("Initial volume modulation phase outside curve");
            return state;
        }

        std::int8_t InitialLevel(int randomOffset = 0, int noteVolume = 127) const {
            auto const randomized = std::bit_cast<std::int32_t>(std::uint32_t(baseVolume) +
                (randomVolumeRange ? std::uint32_t(randomOffset) : 0));
            auto const bank = std::clamp(randomized, -128, 127);
            if (noteVolume < 0 || noteVolume > 127) throw std::out_of_range("Bank note volume outside seven-bit range");
            return static_cast<std::int8_t>(bank * noteVolume / 127);
        }
        std::int8_t LevelFromBase(VoiceEnvelope const &state, std::int8_t bank, std::int8_t master = 127) const {
            std::optional<std::int8_t> modulation;
            if (!modulationCurve.empty()) modulation = modulationCurve.at(state.volumePhase);
            return EvaluateVoiceVolume(master, static_cast<std::int16_t>(state.volume >> 16), bank,
                                       static_cast<std::int16_t>(state.amplitude >> 16), modulation, volumeCurve);
        }
        std::int8_t Level(VoiceEnvelope const &state, std::int8_t master = 127, int randomOffset = 0, int noteVolume = 127) const {
            return LevelFromBase(state, InitialLevel(randomOffset, noteVolume), master);
        }
    };
} // namespace OpenNFS::NFS4
