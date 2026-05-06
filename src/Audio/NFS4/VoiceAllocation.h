#pragma once

#include "VoiceOwnership.h"
#include <limits>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    struct VoiceAllocationSlot : VoiceOwnership {
        std::uint32_t timestamp{};
        std::uint8_t priority{}, ownerSlot{}, groupTail{};
        std::array<std::uint8_t, 4> children{};
    };
    using VoiceAllocationSlots = std::array<VoiceAllocationSlot, MiddlewareVoiceCount>;

    // 00564b1c. Backend StopAndConfirm(handle) performs immediate group stop
    // and reports whether the handle is now invalid. It may update slots.
    // Requests above five would overwrite adjacent fields in the original
    // four-byte child list; reject those malformed requests on the host.
    template <class Backend>
    int AllocateVoiceSlots(VoiceAllocationSlots &slots, std::uint32_t mask, int count, int limit,
                           std::uint8_t priority, std::uint32_t clock, std::uint32_t &generation,
                           int &handle, Backend &backend) {
        if (count < 1 || count > 5 || limit < 0 || limit > int(slots.size()))
            throw std::out_of_range("Invalid middleware voice allocation bounds");
        generation += MiddlewareVoiceCount;
        if (std::bit_cast<std::int32_t>(generation) < 0) generation = 0;
        std::array<unsigned, 5> selected{};
        int found = 0;
        auto available = [&](unsigned slot) {
            return (mask & (std::uint32_t(1) << slot)) &&
                   std::find(selected.begin(), selected.begin() + found, slot) == selected.begin() + found;
        };
        for (int pass = 0; pass < count; ++pass) {
            int best = -1;
            auto oldest = std::numeric_limits<std::uint32_t>::max();
            for (int i = 0; i < limit; ++i) {
                if (available(i) && slots[i].status == 0 && slots[i].timestamp < oldest) {
                    best = i;
                    oldest = slots[i].timestamp;
                }
            }
            if (best >= 0) selected[found++] = unsigned(best);
        }
        // The original threshold is 102, independent of the incoming priority.
        // Equal-priority candidates use unsigned timestamp order, then slot order.
        constexpr int InitialStealPriority = 102;
        for (int pass = found; pass < count; ++pass) {
            int best = -1, lowest = InitialStealPriority;
            auto oldest = std::numeric_limits<std::uint32_t>::max();
            for (int i = 0; i < limit; ++i) {
                auto const &voice = slots[i];
                if (available(i) && (voice.priority < lowest || (voice.priority == lowest && voice.timestamp < oldest))) {
                    best = i;
                    lowest = voice.priority;
                    oldest = voice.timestamp;
                }
            }
            if (best >= 0) selected[found++] = unsigned(best);
        }
        if (found != count) return -9;
        handle = std::bit_cast<std::int32_t>(generation | selected[0]);
        for (int i = 0; i < found; ++i) {
            auto &voice = slots[selected[i]];
            if (voice.status == 1) {
                int const previous = voice.handle >= 0 ? voice.handle : slots.at(voice.ownerSlot).handle;
                if (!backend.StopAndConfirm(previous)) {
                    for (int j = i - 1; j >= 0; --j) slots[selected[j]].status = 0;
                    return -9;
                }
            }
            voice.status = 1;
            voice.timestamp = clock;
            voice.priority = priority;
        }
        auto &root = slots[selected[0]];
        root.handle = handle;
        for (int i = 1; i < found; ++i) {
            root.children[i - 1] = static_cast<std::uint8_t>(selected[i]);
            auto &child = slots[selected[i]];
            child.handle = -1;
            child.ownerSlot = static_cast<std::uint8_t>(selected[0]);
        }
        return int(selected[0]);
    }
}
