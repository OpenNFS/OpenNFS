#pragma once

#include "SoundRandom.h"
#include <array>

namespace OpenNFS::NFS4 {
    // Numeric controls used by 00564154. Pointer relocation belongs to the
    // asset loader; parameter 0x19 uses the host's default envelope when absent.
    struct BankParameters {
        std::array<int, 38> values{};
        int noteDetune{};

        BankParameters() {
            values[0] = 1;
            values[0x1b] = 15;
            BeginVariant();
        }
        // 00563c28 resets controls between variants, but retains sample kind,
        // output mode and note-detune range (00563c10 initializes them once).
        void BeginVariant() {
            constexpr std::array<unsigned, 31> reset{
                1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,21,23,25,28,29,30,31,32,33,34,35,37};
            for (auto code : reset) values[code] = 0;
            values[2] = values[4] = values[14] = values[28] = 127;
            values[5] = values[8] = -1;
            values[7] = 60;
            values[9] = values[11] = values[37] = 1;
            values[12] = 64;
        }
        template <class Random>
        void Apply(unsigned code, int value, Random &random) {
            if (code >= values.size()) return;
            values[code] = value;
            if (code == 0x24) noteDetune = RandomSoundOffset(value, random);
        }
    };
}
