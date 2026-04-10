#pragma once

#include <algorithm>
#include <span>
#include <stdexcept>
#include <vector>

namespace OpenNFS::NFS4 {
    struct RaceOrderVehicle {
        int roadRow{}, progress{}, roadOrderIndex{};
    };

    // 0x0044ee00 maintains two persistent permutations, not race finishing
    // positions. Ties retain the preceding order before the reverse-race flip.
    // Consequently cars sharing a row exchange order on successive reverse
    // ticks. A descending comparator would lose this original behavior.
    inline void UpdateRaceVehicleOrder(std::span<RaceOrderVehicle> vehicles,
                                      std::span<unsigned> roadOrder, std::span<unsigned> progressOrder,
                                      bool reversedRace) {
        auto validate = [&](std::span<unsigned const> order) {
            if (order.size() != vehicles.size())
                throw std::invalid_argument("NFS4 vehicle order must cover every registered vehicle");
            std::vector<bool> seen(vehicles.size());
            for (auto index : order) {
                if (index >= vehicles.size() || seen[index])
                    throw std::invalid_argument("NFS4 vehicle order must be a permutation");
                seen[index] = true;
            }
        };
        validate(roadOrder);
        validate(progressOrder);
        auto sort = [&](std::span<unsigned> order, auto key) {
            for (std::size_t i = 1; i < order.size(); ++i) {
                unsigned const vehicle = order[i];
                auto j = i;
                while (j > 0 && key(vehicles[vehicle]) < key(vehicles[order[j-1]])) {
                    order[j] = order[j-1];
                    --j;
                }
                order[j] = vehicle;
            }
        };
        sort(roadOrder, [](RaceOrderVehicle const &v) { return v.roadRow; });
        if (reversedRace) std::reverse(roadOrder.begin(), roadOrder.end());
        for (std::size_t i = 0; i < roadOrder.size(); ++i)
            vehicles[roadOrder[i]].roadOrderIndex = int(i);
        sort(progressOrder, [](RaceOrderVehicle const &v) { return v.progress; });
    }
}
