#pragma once
#include "../FogDistance.h"

namespace OpenNFS::NFS4 {
    struct FogDistance {
        static int WorldRange(int density) {
            // 004bfb30 sends zero explicitly; NFS3 instead retains its state.
            return density==0 ? 0 : Fog::RangeFromDensity(density);
        }

        static int GlideRange(int command) {
            // Installed HS Glide driver state 14 recognizes integer ranges
            // only in 1..4095. Larger integer bit patterns are interpreted as
            // float densities and produce an all-zero table for game ranges.
            constexpr int MaximumIntegerRange=4095;
            return command>0 && command<=MaximumIntegerRange ? command : 0;
        }
    };
}
