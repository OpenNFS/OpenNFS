#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>

namespace OpenNFS::NFS4 {
    struct TrackVoiceControls {
        bool play{};
        int channel{}, slot{}, pitch{}, volume{}, pan{};
    };

    // 00421c10, shared by static and animated track emitters. Call this before
    // choosing a new intermittent phase: its track-specific gate also uses RNG.
    template <class Random>
    TrackVoiceControls PrepareTrackVoice(int channel, int slot, int pitch, int rateQ16, int volume, int pan,
                                         int player, bool splitScreen, bool suppressed, int originalTrack, Random &random) {
        if (suppressed) return {};
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        if (splitScreen) {
            pan = player ? 0xc000 : 0x3fff;
            if (player) channel = wrap(std::uint32_t(channel) + 14u);
        }
        pitch = wrap(std::uint32_t(pitch) * std::uint32_t(rateQ16)) / 65536;
        if (originalTrack == 10 && slot == 4 && random.Next() % 100 > 50) return {};
        return {true, channel, slot, pitch, volume, pan};
    }

    struct TrackEmitterRequest {
        bool play{}, loopSelected{}, randomizePhase{};
        int channel{}, slot{}, volume{}, pan{};
    };

    // Original 00437d00, following fixed-point listener geometry (00429420).
    // FRD sound-source type: low word is the bank slot; high word 1 requests
    // intermittent playback. Other values compete for the single loop channel.
    inline TrackEmitterRequest PrepareTrackEmitter(std::uint32_t type, int distanceQ16, int lateralQ16,
                                                    int forwardQ16, std::uint32_t frame, int randomPhase,
                                                    bool loopSelected, bool mirrored) {
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        auto const distance = distanceQ16 >> 12;
        auto const squared = wrap(std::uint32_t(distance) * std::uint32_t(distance)) >> 10;
        int const volume = squared ? std::min(65536 / squared, 127) : 127;

        int side = lateralQ16 / 1024 + 64;
        if (mirrored) side = 127 - side;
        // Original 0042e310 maps the projected side and forward sign to pan.
        if (forwardQ16 <= 0) side = 255 - side;
        int pan = wrap(std::uint32_t(side) * 256u - 0x3ffeu);
        if (pan < 0) pan = wrap(std::uint32_t(side) * 256u + 0xc002u);

        bool const intermittent = (type >> 16) == 1;
        bool const play = intermittent ? int((frame & 63u) >> 3) == randomPhase : !loopSelected;
        return {play, loopSelected || (!intermittent && play), intermittent && play,
                intermittent ? 19 : 18, int(type & 0xffffu), volume, pan};
    }
}
