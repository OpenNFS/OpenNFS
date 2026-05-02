#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    // Original 005c6248: first-octant angle for a rounded 8-bit component ratio.
    inline constexpr std::array<std::uint8_t, 257> ListenerAngleTable{
        0,   1,   1,   2,   3,   3,   4,   4,   5,   6,   6,   7,   8,   8,   9,   10,  10,  11,  11,  12,  13,  13,  14,  15,  15,  16,
        16,  17,  18,  18,  19,  20,  20,  21,  22,  22,  23,  23,  24,  25,  25,  26,  27,  27,  28,  28,  29,  30,  30,  31,  31,  32,
        33,  33,  34,  34,  35,  36,  36,  37,  38,  38,  39,  39,  40,  41,  41,  42,  42,  43,  44,  44,  45,  45,  46,  46,  47,  48,
        48,  49,  49,  50,  51,  51,  52,  52,  53,  53,  54,  55,  55,  56,  56,  57,  57,  58,  58,  59,  60,  60,  61,  61,  62,  62,
        63,  63,  64,  65,  65,  66,  66,  67,  67,  68,  68,  69,  69,  70,  70,  71,  71,  72,  72,  73,  74,  74,  75,  75,  76,  76,
        77,  77,  78,  78,  79,  79,  80,  80,  81,  81,  82,  82,  83,  83,  84,  84,  84,  85,  85,  86,  86,  87,  87,  88,  88,  89,
        89,  90,  90,  91,  91,  91,  92,  92,  93,  93,  94,  94,  95,  95,  96,  96,  96,  97,  97,  98,  98,  99,  99,  99,  100, 100,
        101, 101, 102, 102, 102, 103, 103, 104, 104, 104, 105, 105, 106, 106, 106, 107, 107, 108, 108, 108, 109, 109, 110, 110, 110, 111,
        111, 112, 112, 112, 113, 113, 113, 114, 114, 115, 115, 115, 116, 116, 116, 117, 117, 118, 118, 118, 119, 119, 119, 120, 120, 120,
        121, 121, 121, 122, 122, 122, 123, 123, 123, 124, 124, 124, 125, 125, 125, 126, 126, 126, 127, 127, 127, 128, 128,
    };
    // Original 0054af00. One turn is 1024 units. The zero vector follows the
    // original diagonal branch and returns 128; callers handle zero distance.
    inline int ListenerAngle(int lateral, int forward) {
        if (lateral == std::numeric_limits<int>::min() || forward == std::numeric_limits<int>::min())
            throw std::out_of_range("Listener angle component cannot be negated");
        unsigned quadrant = (forward < 0 ? 2u : 0u) | (lateral < 0 ? 4u : 0u);
        unsigned a = static_cast<unsigned>(lateral < 0 ? -lateral : lateral);
        unsigned b = static_cast<unsigned>(forward < 0 ? -forward : forward);
        int angle = 128;
        if (a != b) {
            if (a > b) {
                auto const temp = a;
                a = b;
                b = temp;
                quadrant |= 1;
            }
            auto const ratio = (std::uint64_t(a) << 32) / b;
            auto const index = (ratio >> 24) + ((ratio >> 23) & 1);
            angle = ListenerAngleTable[index];
        }
        switch (quadrant) {
        case 0:
            return angle;
        case 1:
            return 256 - angle;
        case 2:
            return 512 - angle;
        case 3:
            return 256 + angle;
        case 4:
            return -angle;
        case 5:
            return angle - 256;
        case 6:
            return angle - 512;
        default:
            return -angle - 256;
        }
    }
    using AudioVector = std::array<float, 3>;
    inline AudioVector AudioDelta(AudioVector const &source, AudioVector const &listener) {
        return {source[0] - listener[0], source[1] - listener[1], source[2] - listener[2]};
    }
    inline float AudioDot(AudioVector const &a, AudioVector const &b) {
        float const x = a[0] * b[0], y = a[1] * b[1], z = a[2] * b[2];
        float const xy = x + y;
        return xy + z;
    }
    inline int AudioRound(float value) {
        double const rounded = std::nearbyint(double(value));
        if (!std::isfinite(rounded) || rounded < std::numeric_limits<int>::min() || rounded > std::numeric_limits<int>::max())
            return std::numeric_limits<int>::min();
        return static_cast<int>(rounded);
    }
    // Original 004293f0 / 00546f60, under the game's nearest rounding mode.
    inline int ListenerDistance(AudioVector const &listener, AudioVector const &source) {
        auto const delta = AudioDelta(source, listener);
        return AudioRound(std::sqrt(AudioDot(delta, delta)));
    }
    // Original 00427440; the caller divides this Q16 projection by rounded
    // listener distance to obtain the engine's front/rear layer balance control.
    inline int ListenerDirectionProjection(AudioVector const &listener, AudioVector const &source, AudioVector const &sourceForward) {
        return AudioRound(AudioDot(AudioDelta(source, listener), sourceForward) * 65536.f);
    }
    // Original 00427520 and 004e9c80. Velocities and positions must use original
    // game units. Missing velocity pointers contribute zero radial motion.
    inline int ListenerDoppler(AudioVector const &listener, AudioVector const &source,
                               AudioVector const *sourceVelocity, AudioVector const *listenerVelocity) {
        auto direction = AudioDelta(source, listener);
        float const length = std::sqrt(AudioDot(direction, direction));
        if (length != 0.f) {
            float const reciprocal = 1.f / length;
            for (auto &component : direction) component *= reciprocal;
        }
        float radial = 0.f;
        if (sourceVelocity) radial = AudioDot(direction, *sourceVelocity) + radial;
        if (listenerVelocity) radial -= AudioDot(direction, *listenerVelocity);
        constexpr float PropagationSpeed = 220.f; // Original double at 005922d1, evaluated with x87 PC24.
        float const denominator = radial + PropagationSpeed;
        float const ratio = PropagationSpeed / denominator;
        return AudioRound(ratio * 65536.f);
    }
    // Original 00429350. Axes are supplied in original game coordinates.
    inline std::uint16_t ListenerPan(AudioVector const &listener, AudioVector const &right, AudioVector const &forward,
                                     AudioVector const &source, bool mirrored) {
        auto const delta = AudioDelta(source, listener);
        int lateral = AudioRound(AudioDot(delta, right) * 65536.f);
        int const longitudinal = AudioRound(AudioDot(delta, forward) * 65536.f);
        if (mirrored)
            lateral = static_cast<int>(-std::int64_t(lateral));
        return static_cast<std::uint16_t>(ListenerAngle(lateral >> 8, longitudinal >> 8) * 64);
    }
} // namespace OpenNFS::NFS4
