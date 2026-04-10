#pragma once
#include "AILanePolicy.h"
#include <optional>
#include <span>

namespace OpenNFS::NFS4 {
    struct AIObservedVehicle {
        unsigned row{};
        AILaneFootprint lanes;
        bool active{true};
        bool priority{}; // Original vehicle flag 0x20.
    };
    struct AILaneNeighbor {
        std::optional<std::size_t> vehicle;
        int rowDistance{};
        bool centered{};
    };
    struct AITrafficObservation {
        std::array<AILaneNeighbor,3> ahead, behind; // Left, current, right.
        int searchRows{};
        bool priorityBehind{};
    };
    // 0x004199f0, with scratch initialization from 0x0041afd0. Vehicle references
    // are indices into the supplied snapshot, not pointers into race ownership.
    [[nodiscard]] AITrafficObservation ObserveAITraffic(std::span<AIObservedVehicle const> vehicles,
        std::size_t self, unsigned rowCount, float roadSpeed, bool oppositeDirection, bool reversedRace);
}
