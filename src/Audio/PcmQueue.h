#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>

namespace OpenNFS {
    // One producer and one consumer. Positions publish complete stereo frames;
    // neither thread can see half-written samples or overwrite unread data.
    class PcmQueue {
      public:
        static constexpr std::size_t CapacityFrames=65536;
        // Producer-side queue depth; the consumer can only make more room.
        std::size_t BufferedFrames() const {
            return static_cast<std::size_t>(m_write.load(std::memory_order_relaxed) - m_read.load(std::memory_order_acquire));
        }
        std::size_t Write(std::span<std::int16_t const> stereo) {
            auto const write=m_write.load(std::memory_order_relaxed);
            auto const read=m_read.load(std::memory_order_acquire);
            auto const count=std::min(stereo.size()/2,CapacityFrames-static_cast<std::size_t>(write-read));
            for (std::size_t i=0; i<count; ++i) {
                auto const index=(write+i)%CapacityFrames;
                m_samples[index*2]=stereo[i*2];
                m_samples[index*2+1]=stereo[i*2+1];
            }
            m_write.store(write+count,std::memory_order_release);
            return count;
        }
        std::size_t Read(std::span<float> stereo, float gain) noexcept {
            auto const read=m_read.load(std::memory_order_relaxed);
            auto const write=m_write.load(std::memory_order_acquire);
            auto const count=std::min(stereo.size()/2,static_cast<std::size_t>(write-read));
            for (std::size_t i=0; i<count; ++i) {
                auto const index=(read+i)%CapacityFrames;
                stereo[i*2]=m_samples[index*2]*(gain/32768.f);
                stereo[i*2+1]=m_samples[index*2+1]*(gain/32768.f);
            }
            std::fill(stereo.begin()+count*2,stereo.end(),0.f);
            m_read.store(read+count,std::memory_order_release);
            return count;
        }
      private:
        std::array<std::int16_t,CapacityFrames*2> m_samples{};
        std::atomic<std::uint64_t> m_read{},m_write{};
    };
}
