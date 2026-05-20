#pragma once

#include <cstdint>
#include <optional>

namespace OpenNFS::NFS3 {
    inline constexpr int kRaceStartTick = 512;
    inline constexpr int kStartSignalInterval = 64;

    enum class StartSignal : std::uint8_t { Go, One, Two, Three, None };
    struct RaceStartState {
        StartSignal signal{StartSignal::None};
        bool running{};
    };
    struct StartSignalEvent {
        StartSignal signal;
        unsigned soundIndex;
        std::uint32_t colour; // Original packed ARGB material colour.
    };

    // Countdown portion of 0x004c48d0, before the scheduled callbacks.
    // Sound and presentation are returned as events for the host to consume.
    [[nodiscard]] inline std::optional<StartSignalEvent> StepRaceStart(RaceStartState &state, int tick) {
        if (state.running || tick < kRaceStartTick - 3 * kStartSignalInterval) return std::nullopt;
        StartSignal next;
        if (tick >= kRaceStartTick) { state.running = true; next = StartSignal::Go; }
        else if (tick >= kRaceStartTick - kStartSignalInterval) next = StartSignal::One;
        else if (tick >= kRaceStartTick - 2 * kStartSignalInterval) next = StartSignal::Two;
        else next = StartSignal::Three;
        if (next == state.signal) return std::nullopt;
        state.signal = next;
        switch (next) {
        case StartSignal::Three: return StartSignalEvent{next, 0, 0xffcf0000};
        case StartSignal::Two: return StartSignalEvent{next, 1, 0xffcf7700};
        case StartSignal::One: return StartSignalEvent{next, 2, 0xffcfcf00};
        case StartSignal::Go: return StartSignalEvent{next, 3, 0xff007f40};
        default: return std::nullopt;
        }
    }
}
