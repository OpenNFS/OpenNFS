#pragma once

namespace OpenNFS::NFS4 {
    // 0x0041d600. Original track selection IDs and virtual-road row indices.
    // These are race rules, separate from vehicle motion and replaceable by a
    // future controller. Preserve the executable's rounded conversion values.
    [[nodiscard]] inline float OriginalRoadSpeedLimit(int track, int row) {
        constexpr float k50Kph = 13.889f, k65Kph = 18.0557f;
        constexpr float k80Kph = 22.2224f, k100Kph = 27.778f;
        constexpr float k20Mph = 8.9406f, k30Mph = 13.4109f, k35Mph = 15.64605f;
        constexpr float k45Mph = 20.11635f, k50Mph = 22.3515f, k55Mph = 24.58665f;
        constexpr float k65Mph = 29.05695f, k70Mph = 31.2921f, k250Mph = 111.7575f;
        switch (track) {
        case 0: return row > 126 && row < 676 ? k50Kph : k80Kph;
        case 1: return (row > 393 && row < 628) || (row > 26 && row < 327) ? k100Kph : k50Kph;
        case 2: return k50Kph;
        case 3: case 5: return k80Kph;
        case 4: return row < 9 || row > 236 ? k80Kph : k50Kph;
        case 6: return k65Kph;
        case 7: case 8: case 9: return k250Mph;
        case 10: return row > 488 && row < 631 ? k30Mph : k50Mph;
        case 11:
            if (row > 790 && row < 1001) return k70Mph;
            return row > 170 && row < 1001 ? k65Mph : k55Mph;
        case 12: return k50Mph;
        case 13: return row > 1320 && row < 1391 ? k50Kph : k80Kph;
        case 14: return row > 295 && row < 340 ? k20Mph : k50Mph;
        case 15: case 16: return k50Mph;
        case 17: return row > 1549 && row < 1631 ? k50Kph : k80Kph;
        case 18: return row > 400 && row < 1001 ? k35Mph : k45Mph;
        default: return k45Mph;
        }
    }
}
