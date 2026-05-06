#pragma once

#include "VoiceDispatch.h"

namespace OpenNFS::NFS4 {
    struct VoiceChannel {
        int handle{-1}, selector{-1};
    };

    // 0042ce90. A failed start still replaces the channel's remembered selector.
    // In particular, negative middleware errors other than -1 are retained and
    // receive subsequent control/release calls just like the original handles.
    // Backend supplies Start, Stop, SetVolume, SetPitch and SetPan. The returned
    // accounting adjustment excludes increments performed inside Start itself.
    template <class Backend>
    int DispatchVoiceChannel(VoiceChannel &state, int channel, int selector, int pitch, int volume, int pan,
                              VoiceMixSettings const &mix, Backend &backend) {
        auto const request = PrepareVoiceDispatch(channel, selector, pitch, volume, pan, state.selector, state.handle != -1, mix);
        int accountingAdjustment = 0;
        if (request.start) {
            if (request.stopPrevious) {
                backend.Stop(state.handle);
                --accountingAdjustment;
            }
            state.handle = backend.Start(request);
            state.selector = request.slot;
            if (request.retrigger) --accountingAdjustment;
        } else {
            backend.SetVolume(state.handle, request.volume);
            backend.SetPitch(state.handle, request.pitch);
            backend.SetPan(state.handle, request.pan);
        }
        return accountingAdjustment;
    }

    // 0042cdf0. Release ramps to -1 over five middleware ticks, unlike Stop. A -1
    // handle leaves even a stale selector untouched; disabled audio does too.
    template <class Backend>
    int ReleaseVoiceChannel(VoiceChannel &state, bool enabled, Backend &backend) {
        if (!enabled || state.handle == -1) return 0;
        backend.Release(state.handle);
        state = {};
        return -1;
    }
}
