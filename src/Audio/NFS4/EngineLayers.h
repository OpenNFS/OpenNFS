#pragma once

#include <NFS4/PC/EngineSoundTable.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    // Original 005aed80. Used for both table crossfade and low/high-slot balance.
    inline constexpr std::array<std::uint8_t, 128> EngineGainCurve{
        0,   3,   7,   10,  13,  16,  19,  22,  24,  27,  29,  31,  33,  35,  37,  39,  41,  43,  45,  46,  48,  50,  51,  53,  54,  55,
        57,  58,  60,  61,  62,  63,  65,  66,  67,  68,  69,  70,  71,  72,  73,  74,  75,  76,  77,  78,  79,  80,  81,  82,  83,  84,
        84,  85,  86,  87,  88,  88,  89,  90,  91,  91,  92,  93,  94,  94,  95,  96,  96,  97,  98,  98,  99,  100, 100, 101, 101, 102,
        103, 103, 104, 104, 105, 106, 106, 107, 107, 108, 108, 109, 109, 110, 110, 111, 111, 112, 112, 113, 113, 114, 114, 115, 115, 116,
        116, 117, 117, 118, 118, 119, 119, 119, 120, 120, 121, 121, 122, 122, 122, 123, 123, 124, 124, 125, 125, 125, 126, 127};

    struct EngineLayerTarget {
        int bankSlot = -1;
        int volume = 0;
        std::uint8_t pitch = 0;
        // The original stops a layer before applying the final slot-group gain.
        // A running voice can therefore have zero output volume.
        bool running = false;
    };

    // Control portion of 0042f350, independent of sample playback and voice IDs.
    inline EngineLayerTarget EvaluateEngineLayer(LibOpenNFS::NFS4::EngineSoundLayer const &layer, std::size_t curveIndex, int masterVolume,
                                                 int tableBlend, int slotGroupBlend, bool secondTable, bool boosted) {
        constexpr int MaxVolume = 127;
        constexpr int HighSlotGroup = 64;
        if (curveIndex >= layer.CurveSize || masterVolume < 0 || masterVolume > MaxVolume || tableBlend < 0 || tableBlend > MaxVolume ||
            slotGroupBlend < 0 || slotGroupBlend > MaxVolume)
            throw std::out_of_range("Engine layer control outside original table range");
        EngineLayerTarget target;
        target.bankSlot = layer.bankSlot;
        if (layer.bankSlot < 0)
            return target;
        target.pitch = layer.pitch[curveIndex];
        int volume = (int(layer.volume[curveIndex]) * masterVolume) >> 7;
        volume = (volume * EngineGainCurve[secondTable ? tableBlend : MaxVolume - tableBlend]) >> 7;
        if (volume == 0)
            return target;
        target.running = true;
        if (boosted)
            volume = (volume * 5) >> 2;
        volume = std::min(volume, MaxVolume);
        auto const balance = layer.bankSlot < HighSlotGroup ? slotGroupBlend : (MaxVolume - slotGroupBlend) >> 1;
        target.volume = (volume * EngineGainCurve[balance]) >> 7;
        return target;
    }

    inline int AdvanceEngineVolume(int current, int target) {
        constexpr int VolumeStep = 2; // Original per-update slew, not per audio sample.
        return current + std::clamp(target - current, -VolumeStep, VolumeStep);
    }
} // namespace OpenNFS::NFS4
