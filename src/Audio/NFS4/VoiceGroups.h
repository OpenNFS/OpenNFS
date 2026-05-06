#pragma once

#include "VoiceAllocation.h"

namespace OpenNFS::NFS4 {
    // 00563d88. Zero means ungrouped; IDs in use by any nonzero-status slot
    // cannot be reused, including a completed group's retained handle.
    inline std::uint8_t NextVoiceGroup(VoiceAllocationSlots const &voices, std::uint8_t &previous) {
        for (;;) {
            previous = static_cast<std::uint8_t>(previous + 1);
            if (!previous) previous = 1;
            bool const used = std::any_of(voices.begin(), voices.end(), [&](auto const &voice) {
                return voice.status != 0 && voice.group == previous;
            });
            if (!used) return previous;
        }
    }

    // 00564e04. The last variant's handle is retained in status 2 when its
    // sample finishes ahead of its group. It remains addressable until the
    // final other member completes, at which point both slots become free.
    inline void CompleteVoiceSlot(VoiceAllocationSlots &voices, unsigned slot, std::uint32_t clock) {
        auto &voice = voices.at(slot);
        auto free = [&](VoiceAllocationSlot &item) { item.status = 0; item.timestamp = clock; };
        if (!voice.group) { free(voice); return; }
        int members = 0, tail = -1;
        for (unsigned i = 0; i < voices.size(); ++i) {
            auto const &item = voices[i];
            if (item.group == voice.group && item.handle >= 0 && item.status) {
                ++members;
                if (item.groupTail) tail = int(i);
            }
        }
        if (members != 1) {
            // Invalid group metadata makes the original read before its table.
            // Do not reproduce that out-of-bounds access in the host backend.
            if (tail < 0) throw std::invalid_argument("Voice group has no retained handle");
            auto &last = voices[tail];
            if (last.status == 2 && slot != unsigned(tail) && members == 2) {
                free(voice); free(last); return;
            }
            if (last.status == 1 && slot == unsigned(tail)) {
                last.status = 2; return;
            }
        }
        free(voice);
    }
}
