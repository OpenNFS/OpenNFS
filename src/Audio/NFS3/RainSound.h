#pragma once

#include <array>
#include <cstdint>

namespace OpenNFS::NFS3 {
    // 004182b0, ordinary effect-bank volume and stereo angular-pan conversion.
    // Host channel gains use a linear pan law; original mixer attenuation is
    // separate from these recovered game-side controls.
    inline std::array<float,2> RainSoundGains(unsigned volume, std::uint16_t angle) {
        constexpr unsigned kEffectsLevel = 127, kEffectsScale = 55;
        unsigned const level = (kEffectsLevel * kEffectsScale * volume) >> 14;
        unsigned const pan = (angle > 0x3fff && angle < 0xc000 ? 0xbfff-angle : (angle+0x4000)&0xffff) >> 8;
        float const gain = static_cast<float>(level) / 127.f;
        float const right = static_cast<float>(pan) / 127.f;
        return {gain*(1.f-right),gain*right};
    }
}
