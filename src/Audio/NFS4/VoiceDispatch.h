#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    struct VoiceMixSettings {
        int effects{}, secondary{}, firstEngine{}, secondEngine{}, otherEngine{}, trackEffects{};
        int track{};
        bool specialFlags{}, stereo{};
    };
    struct VoiceDispatch {
        int bank{}, slot{}, pitch{}, volume{}, pan{};
        bool start{}, stopPrevious{}, retrigger{};
    };
    // 0042ce90. Bank numbers index the original 12-byte bank records at 005cf098.
    // They are logical bindings, not host handles or guessed asset filenames.
    inline VoiceDispatch PrepareVoiceDispatch(int channel, int selector, int pitch, int volume, int pan,
                                              int previousSelector, bool previousVoice, VoiceMixSettings const &mix) {
        constexpr std::array<int, 39> ChannelBanks{0,1,0,1,2,2,2,2,2,2,2,2,2,2,2,2,0,22,3,3,3,3,2,2,2,2,3,1,1,1,1,2,3,3,3,3,3,5,5};
        if (channel < 0 || channel >= int(ChannelBanks.size())) throw std::out_of_range("Original sound channel outside table");
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        auto multiply = [&](int a, int b) { return wrap(std::uint32_t(a) * std::uint32_t(b)); };
        VoiceDispatch result;
        result.slot = selector;
        result.pitch = std::clamp(pitch, 0, 127);
        volume = std::clamp(volume, 0, 127);
        bool const trackChannel = channel == 18 || channel == 19 || channel == 26 || channel == 32 || channel == 33 ||
                                  channel == 36 || channel == 20 || channel == 21 || channel == 34 || channel == 35;
        if (mix.specialFlags && (channel == 16 || channel == 17) && selector == 127) result.bank = 2;
        else if (trackChannel) {
            result.bank = 3;
            if (mix.track == 3 && (channel == 20 || channel == 34)) volume = std::min(volume + (volume >> 1), 127);
        } else {
            switch (selector) {
            case 0: result.bank = 1; break;
            case 2: result.bank = 0; break;
            case 10: case 11: result.bank = 2; break;
            case 12: result.bank = 5; result.slot = 1; break;
            default: result.bank = ChannelBanks[channel]; break;
            }
        }
        int gain;
        if (result.bank == 0 && result.slot == 2) gain = multiply(mix.firstEngine, mix.secondary);
        else if (result.bank == 22 && result.slot == 2) gain = multiply(mix.secondEngine, mix.secondary);
        else if (channel >= 8 && channel <= 11) gain = multiply(65, mix.secondary);
        else if (channel == 16 || channel == 17) gain = multiply(80, mix.effects);
        else if (result.bank == 3) gain = 0; // Bank 3 starts at the requested level.
        else if ((channel >= 4 && channel <= 7) || (channel >= 22 && channel <= 25) || (channel >= 27 && channel <= 30))
            gain = multiply(result.bank == 1 ? wrap(std::uint32_t(mix.otherEngine) + 10) : 95, mix.effects);
        else if (channel == 37 || channel == 38) gain = multiply(wrap(std::uint32_t(mix.otherEngine) + 10), mix.effects);
        else gain = multiply(50, mix.effects);
        result.volume = result.bank == 3 && !(channel >= 8 && channel <= 11) && channel != 16 && channel != 17 ?
                            volume : multiply(gain, volume) >> 14;
        result.retrigger = channel == 31 || channel == 19 || channel == 33;
        result.start = result.retrigger || previousSelector != result.slot;
        result.stopPrevious = !result.retrigger && result.start && previousVoice && channel > 3;
        result.pan = pan;
        if (result.retrigger) result.pitch = 64;
        else if (result.start && channel >= 8 && channel <= 11) result.volume = 0;
        else if (!result.start) {
            if (result.bank == 3) result.volume = multiply(multiply(mix.trackEffects, mix.effects), volume) >> 14;
            if (!mix.stereo) result.pan = 0;
        }
        return result;
    }
} // namespace OpenNFS::NFS4
