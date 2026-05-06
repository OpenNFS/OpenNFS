#pragma once

#include <bit>
#include <cstdint>

namespace OpenNFS::NFS4 {
    // Controls supplied to the bank allocator by 0042e1f0. The allocator also
    // receives 00549c20's fixed defaults; allocation/variant selection belongs
    // to the backend, rather than to channel ownership.
    struct BankVoiceStart {
        int slot{};
        std::int8_t bank{};
        std::uint8_t note{60}, volume{127}, pitch{64};
        std::uint16_t rate{4096}, pan{};
    };

    struct VoiceStartResult {
        int handle{}, accountingAdjustment{};
    };

    // Bank handles are compared at full width, then narrowed for the original
    // request's signed byte. Track gain is applied here for starts, whereas
    // continuing channels apply it in PrepareVoiceDispatch.
    template <class Backend>
    VoiceStartResult StartBankVoice(bool enabled, int bankHandle, int trackBankHandle, int slot,
                                   int pitch, int volume, int pan, int effectsVolume, int trackVolume,
                                   Backend &backend) {
        if (!enabled) return {-1, 0};
        if (bankHandle == -1) return {0, 0};
        if (bankHandle == trackBankHandle) {
            auto const product = std::uint32_t(trackVolume) * std::uint32_t(effectsVolume) * std::uint32_t(volume);
            volume = std::bit_cast<std::int32_t>(product) >> 14;
        }
        BankVoiceStart request;
        request.slot = slot;
        request.bank = std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(bankHandle));
        request.volume = static_cast<std::uint8_t>(volume);
        request.pitch = static_cast<std::uint8_t>(pitch);
        request.pan = static_cast<std::uint16_t>(pan);
        // The original increments even when the allocator returns an error.
        return {backend.Start(request), 1};
    }
}
