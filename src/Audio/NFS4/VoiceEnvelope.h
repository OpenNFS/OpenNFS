#pragma once
#include <bit>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    struct EnvelopePoint { int ticks{}, target{}; };
    struct VoiceEnvelope {
        int volumeStep{}, volumeTarget{}, volume{}, amplitudeStep{}, amplitude{}, remainingTicks{};
        std::int8_t pointCount{}, pointIndex{};
        std::uint8_t volumePhase{}, volumePeriod{}, pitchPhase{}, pitchPeriod{};
        bool volumeModulation{}, pitchModulation{};
    };
    struct EnvelopeUpdate { bool pitchChanged{}, volumeChanged{}, stopped{}; };

    // Per-active-voice state transition in original timer callback 0054b760.
    // The caller applies pitch/volume recalculation and stops the host voice.
    inline EnvelopeUpdate AdvanceVoiceEnvelope(VoiceEnvelope &state, std::span<EnvelopePoint const> points) {
        auto wrap = [](std::uint32_t value) { return std::bit_cast<std::int32_t>(value); };
        auto phase = [](std::uint8_t &value, std::uint8_t period) {
            value = static_cast<std::uint8_t>(value + 1);
            if (value >= period) value = 0;
        };
        EnvelopeUpdate result;
        if (state.pitchModulation) {
            phase(state.pitchPhase, state.pitchPeriod);
            result.pitchChanged = true;
        }
        if (state.volumeModulation) {
            phase(state.volumePhase, state.volumePeriod);
            result.volumeChanged = true;
        }
        if (state.volumeStep) {
            result.volumeChanged = true;
            state.volume = wrap(std::uint32_t(state.volume) + std::uint32_t(state.volumeStep));
            if (state.volumeStep < 0 ? state.volume <= state.volumeTarget : state.volume >= state.volumeTarget) {
                state.volumeStep = 0;
                state.volume = state.volumeTarget;
            }
            if (state.volume < 0) {
                result.stopped = true;
                return result;
            }
        }
        if (state.amplitudeStep) {
            state.amplitude = wrap(std::uint32_t(state.amplitude) + std::uint32_t(state.amplitudeStep));
            result.volumeChanged = true;
        }
        if (state.remainingTicks == 0) {
            state.pointIndex = std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(state.pointIndex + 1));
            if (state.pointIndex >= state.pointCount) {
                result.stopped = true;
                return result;
            }
            if (state.pointIndex < 0 || static_cast<std::size_t>(state.pointIndex) >= points.size())
                throw std::out_of_range("Voice envelope point outside its data");
            auto const &point = points[state.pointIndex];
            state.remainingTicks = point.ticks < 0 ? std::numeric_limits<int>::max() : point.ticks;
            if (!state.remainingTicks)
                throw std::invalid_argument("Zero-duration voice envelope point");
            auto const difference = wrap((std::uint32_t(point.target) << 16) - std::uint32_t(state.amplitude));
            state.amplitudeStep = difference / state.remainingTicks;
        }
        state.remainingTicks = wrap(std::uint32_t(state.remainingTicks) - 1);
        return result;
    }
} // namespace OpenNFS::NFS4
