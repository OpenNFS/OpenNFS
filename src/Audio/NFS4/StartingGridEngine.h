#pragma once

#include <bit>
#include <cstdint>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    struct StartingGridEngine {
        int rpm{}, rpmStep{}, minimumRPM{}, maximumRPM{}, pauseTicks{}, revCount{}, settleTick{};
    };

    // Original 00428640: nearby engines rev independently before the start.
    // Random is supplied by the caller so race/audio systems can share the
    // original generator without tying this state machine to a global singleton.
    template <class Random>
    int AdvanceStartingGridEngine(StartingGridEngine &state, unsigned voiceSlot, int redlineRPM,
                                  int tick, int startTick, Random &random) {
        if (voiceSlot > 3 || redlineRPM <= 0 || redlineRPM > 100000)
            throw std::invalid_argument("Invalid starting-grid engine parameters");
        constexpr int IdleRPM = 1000, FallingStep = -100, PitchHeadroomRPM = 2000;
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        auto add = [&](int a, int b) { return wrap(std::uint32_t(a) + std::uint32_t(b)); };
        auto pitch = [&](int rpm) { return wrap(std::uint32_t(rpm) * 127u) / (redlineRPM + PitchHeadroomRPM); };
        auto chooseMaximum = [&] {
            state.maximumRPM = redlineRPM + int(random.Next() % 3000) - 2000;
            if (state.maximumRPM < state.minimumRPM) state.minimumRPM = state.maximumRPM - 1000;
        };
        if (!state.rpm) {
            state.rpm = IdleRPM;
            state.minimumRPM = int(random.Next() % 2000) + 3000;
            chooseMaximum();
            state.rpmStep = FallingStep;
            state.pauseTicks = int(voiceSlot * ((random.Next() & 7u) + 4u) + 6u);
            state.revCount = 0;
            state.settleTick = add(add(startTick, -192), int(random.Next() % 124));
            return pitch(add(state.rpm, state.rpmStep));
        }
        int const nextRPM = add(state.rpm, state.rpmStep);
        if (state.pauseTicks) {
            state.rpmStep = FallingStep;
            if (nextRPM < IdleRPM) state.rpmStep = 0;
            state.pauseTicks = add(state.pauseTicks, -1);
        } else if (tick <= state.settleTick) {
            if (nextRPM > state.maximumRPM && state.rpmStep > 0) {
                state.rpmStep = FallingStep;
                state.revCount = add(state.revCount, 1);
                chooseMaximum();
                if ((random.Next() & 1u) + 1u < std::uint32_t(state.revCount)) {
                    state.pauseTicks = int(random.Next() % 20) + 24;
                    state.revCount = 0;
                }
            } else if (nextRPM < state.minimumRPM && state.rpmStep <= 0) {
                state.rpmStep = int(random.Next() % 300) + 200;
            }
        } else {
            if (nextRPM > state.maximumRPM && state.rpmStep > 0) state.rpmStep = FallingStep;
            if (nextRPM < IdleRPM && state.rpmStep <= 0) state.rpmStep = 0;
        }
        // The original keeps the overshoot on a direction change.
        state.rpm = nextRPM;
        return pitch(nextRPM);
    }
}
