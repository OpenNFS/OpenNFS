#pragma once

#include "VoiceEnvelope.h"
#include <array>
#include <algorithm>

namespace OpenNFS::NFS4 {
    inline constexpr unsigned MiddlewareVoiceCount = 32;
    struct VoiceOwnership {
        int handle{-1};
        std::uint8_t status{}, group{};
    };
    using VoiceOwners = std::array<VoiceOwnership, MiddlewareVoiceCount>;

    // 00564f18: the low five bits select a slot; the full handle must still
    // match, so a stale handle cannot control a later occupant of that slot.
    template <class Slot>
    int ResolveVoiceHandle(std::array<Slot, MiddlewareVoiceCount> const &voices, int handle) {
        if (handle < 0) return -8;
        auto const slot = unsigned(handle) & (MiddlewareVoiceCount - 1);
        auto const &voice = voices[slot];
        return voice.status && voice.handle == handle ? int(slot) : -8;
    }

    // Shared selection in 0054ae20 (ramp) and 0054b010 (immediate stop).
    // Group zero addresses just the resolved slot, even if its status is not 1.
    // Nonzero groups affect only active, nonnegative-handle members.
    template <class Slot, class Visitor>
    int VisitVoiceGroup(std::array<Slot, MiddlewareVoiceCount> const &voices, int handle, bool enabled, Visitor &&visit) {
        if (!enabled) return -10;
        int const slot = ResolveVoiceHandle(voices, handle);
        if (slot < 0) return -8;
        auto const group = voices[slot].group;
        if (!group) visit(unsigned(slot));
        else {
            for (unsigned i = 0; i < voices.size(); ++i) {
                auto const &voice = voices[i];
                if (voice.group == group && voice.status == 1 && voice.handle >= 0) visit(i);
            }
        }
        return 0;
    }

    // 0054ae20. Negative targets are deliberate: the envelope callback stops
    // the voice once its volume crosses below zero. Integer division truncates.
    inline void RampVoiceVolume(VoiceEnvelope &envelope, int target, int ticks) {
        envelope.volumeTarget = std::bit_cast<std::int32_t>(std::uint32_t(target) << 16);
        auto const difference = std::bit_cast<std::int32_t>(std::uint32_t(envelope.volumeTarget) - std::uint32_t(envelope.volume));
        envelope.volumeStep = difference / std::max(ticks, 1);
    }
    inline constexpr int ChannelReleaseTicks = 5;
    inline constexpr int ChannelReleaseVolume = -1;
}
