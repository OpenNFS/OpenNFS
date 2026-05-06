#pragma once

#include "VoiceGroups.h"
#include <Shared/Audio/EaAudioHeader.h>
#include <span>

namespace OpenNFS::NFS4 {
    struct BankVariantRange {
        int minimumVelocity{}, maximumVelocity{127}, minimumNote{}, maximumNote{127};
        static BankVariantRange Load(LibOpenNFS::Shared::EaAudioHeader const &header) {
            return {header.SignedProperty(1), header.SignedProperty(2, 127),
                    header.SignedProperty(3), header.SignedProperty(4, 127)};
        }
        bool Matches(std::int8_t note, std::int8_t velocity) const {
            return velocity >= minimumVelocity && velocity <= maximumVelocity &&
                   note >= minimumNote && note <= maximumNote;
        }
    };

    // 00564154 after bank-slot lookup. Each matching variant is allocated in
    // header order; this is layering, not random selection of one variant.
    // Prepare runs even for filtered variants (e.g. property 24 RNG work).
    // The backend owns sample initialization and may mutate the slot table.
    template <class Backend>
    int StartBankVariants(std::span<BankVariantRange const> variants, std::int8_t note, std::int8_t velocity,
                          VoiceAllocationSlots &voices, std::uint8_t &previousGroup, Backend &backend) {
        if (variants.empty()) return -8;
        auto const group = NextVoiceGroup(voices, previousGroup);
        std::array<int, MiddlewareVoiceCount> handles{};
        unsigned count = 0;
        int result = -9;
        for (unsigned i = 0; i < variants.size(); ++i) {
            backend.Prepare(i);
            if (!variants[i].Matches(note, velocity)) continue;
            if (count == handles.size()) throw std::out_of_range("Too many simultaneous bank variants");
            result = backend.Start(i);
            if (result < 0) {
                for (unsigned j = 0; j < count; ++j) backend.Stop(handles[j]);
                return result;
            }
            handles[count++] = result;
        }
        if (!count) return result;
        int last = -1;
        for (unsigned i = 0; i < count; ++i) {
            int const slot = ResolveVoiceHandle(voices, handles[i]);
            if (slot < 0) continue;
            voices[slot].groupTail = 0;
            voices[slot].group = count == 1 ? 0 : group;
            last = slot;
        }
        if (count > 1) {
            if (last < 0) throw std::invalid_argument("No live handles after bank variant allocation");
            voices[last].groupTail = 1;
        }
        return result;
    }
}
