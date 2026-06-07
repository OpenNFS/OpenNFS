#pragma once

#include <array>
#include <cstdint>

namespace OpenNFS::NFS3 {
    // 004e0d88. Explicit state lets callers reproduce the original shared
    // sequence or own an isolated stream without depending on process globals.
    class Random {
      public:
        using State = std::array<std::uint32_t, 6>;
        explicit Random(State state) : m_state(state) {}
        std::uint32_t Next() {
            std::uint64_t sum = static_cast<std::uint64_t>(m_state[5]) + m_state[4];
            m_state[4] = static_cast<std::uint32_t>(sum);
            for (int i = 3; i >= 0; --i) {
                sum = static_cast<std::uint64_t>(static_cast<std::uint32_t>(sum)) + m_state[i] + (sum >> 32);
                if (i != 0) m_state[i] = static_cast<std::uint32_t>(sum);
            }
            auto value = static_cast<std::uint32_t>(sum);
            bool carry = true;
            for (int i = 5; i >= 1 && carry; --i) carry = ++m_state[i] == 0;
            if (carry) ++value;
            m_state[0] = value;
            return value;
        }
        // 004eb230 uses only the low sixteen bits; 1.0 is never returned.
        float Unit() { return static_cast<float>(Next() & 0xffffu) / 65536.f; }
        State const &GetState() const { return m_state; }
      private:
        State m_state;
    };
}
