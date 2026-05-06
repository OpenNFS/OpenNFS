#pragma once

#include "SoundRandom.h"
#include <stdexcept>

namespace OpenNFS::NFS4 {
    struct VoiceInitializationParameters {
        int pan{64}, randomPan{}, panMode{1};
        int rootNote{60}, baseCents{}, randomPitch{}, pitchDepth{};
        int volume{127}, randomVolume{};
        bool noteDetune{}, randomVolumePhase{}, randomPitchPhase{};
        unsigned volumePeriod{}, pitchPeriod{};
    };
    struct InitialVoiceControls {
        int basePan{}, pan{}, baseCents{}, bankVolume{}, pitchDepth{};
        unsigned volumePhase{}, pitchPhase{};
    };

    // 00563dc8 draws pan variation before attempting slot allocation. These
    // draws must not be deferred until successful playback initialization.
    template <class Random>
    int PrepareVoicePan(VoiceInitializationParameters const &p, Random &random) {
        auto value = std::uint32_t(p.pan);
        if (p.randomPan) value += std::uint32_t(RandomSoundOffset(p.randomPan, random));
        return std::clamp(std::bit_cast<std::int32_t>(value), 0, 127);
    }

    // Remaining randomized controls in 00563dc8, after successful allocation.
    // A pan remap, if present, is applied by the caller to the resulting index.
    template <class Random>
    InitialVoiceControls InitializeVoiceControls(VoiceInitializationParameters const &p, int basePan,
                                                int note, int velocity, int panControl, int noteDetune, Random &random) {
        auto shortValue = [](int value) { return int(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(value))); };
        auto byteValue = [](int value) { return int(std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(value))); };
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        InitialVoiceControls result;
        result.basePan = basePan;
        auto cents = std::uint32_t(shortValue(p.baseCents)) +
                     (std::uint32_t(note) - std::uint32_t(shortValue(p.rootNote))) * 100;
        if (p.noteDetune) cents += std::uint32_t(noteDetune);
        if (p.randomPitch) cents += std::uint32_t(RandomSoundOffset(p.randomPitch, random));
        result.baseCents = shortValue(wrap(cents));
        int const adjustedPan = wrap(std::uint32_t(byteValue(p.panMode)) * std::uint32_t(panControl - 64) + 64);
        result.pan = std::clamp(wrap(std::uint32_t(basePan) + std::uint32_t(adjustedPan) - 64), 0, 127);
        auto volume = std::uint32_t(p.volume);
        if (p.randomVolume) volume += std::uint32_t(RandomSoundOffset(p.randomVolume, random));
        int const boundedVolume = std::clamp(wrap(volume), -128, 127);
        result.bankVolume = byteValue(wrap(std::uint32_t(boundedVolume) * std::uint32_t(velocity)) / 127);
        result.pitchDepth = shortValue(shortValue(p.pitchDepth) * 100);
        auto phase = [&](bool enabled, unsigned period) -> unsigned {
            if (!enabled) return 0;
            if (!period) throw std::invalid_argument("Zero randomized voice modulation period");
            return static_cast<std::uint8_t>(random.Next() % period);
        };
        result.volumePhase = phase(p.randomVolumePhase, p.volumePeriod);
        result.pitchPhase = phase(p.randomPitchPhase, p.pitchPeriod);
        return result;
    }
}
