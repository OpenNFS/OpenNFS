#pragma once
#include <cstdint>

namespace OpenNFS::NFS4 {
    // eacsnd.dll 0040299b: 100 Hz callbacks, with mix spans rounded down to
    // sixteen frames while retaining the cumulative remainder. Counters reset
    // after tick 30000 to keep the original 32-bit multiplication bounded.
    class MiddlewareClock {
      public:
        std::uint32_t NextFrames(std::uint32_t sampleRate) noexcept {
            ++m_ticks;
            auto const target = m_ticks * sampleRate / 100;
            auto const count = (target - m_frames) & 0x0ffffff0u;
            m_frames += count;
            if (m_ticks > 30000) m_ticks = m_frames = 0;
            return count;
        }
      private:
        std::uint32_t m_ticks{}, m_frames{};
    };
} // namespace OpenNFS::NFS4
