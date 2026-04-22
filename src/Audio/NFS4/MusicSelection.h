#pragma once
#include <array>
#include <cstdint>

namespace OpenNFS::NFS4 {
    // Original 005474d8 additive generator. The seed is injectable: the game
    // shares this RNG with other systems, whose startup call order is not yet
    // reproduced. Defaults are the six words stored in the executable image.
    struct MusicRandom {
        std::array<std::uint32_t,6> state{4063039062u,2284922601u,3324304687u,117621916u,2654289789u,1876900708u};
        std::uint32_t Next() {
            std::uint64_t sum=std::uint64_t(state[5])+state[4];
            state[4]=static_cast<std::uint32_t>(sum);
            for (int i=3; i>=0; --i) {
                sum=std::uint64_t(static_cast<std::uint32_t>(sum))+state[i]+(sum>>32);
                if (i!=0) state[i]=static_cast<std::uint32_t>(sum);
            }
            auto result=static_cast<std::uint32_t>(sum);
            for (int i=5; i>=1; --i) {
                if (++state[i]!=0) break;
                if (i==1) ++result;
            }
            state[0]=result;
            return result;
        }
    };

    // Original 004200a0 race entry and 0041ffa0 song completion: zero means
    // choose a random game1..game16; a fixed selection repeats that song.
    inline unsigned SelectRaceSong(std::uint32_t randomWord,unsigned selectedSong=0) {
        return selectedSong ? selectedSong : (randomWord&15u)+1;
    }
}
