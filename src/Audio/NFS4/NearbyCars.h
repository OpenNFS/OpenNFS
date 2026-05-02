#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    struct NearbyCar {
        std::uint32_t id{}; // Stable nonzero identity; no dependency on physics storage.
        int distance{};    // Rounded listener distance from 004293f0.
        bool playerVehicle{}, excluded{}, active{}; // Original +1f8 bit 4, +5a8 bit 1, +4.
    };
    struct NearbyCarSlot {
        std::uint32_t id{};
        int distance{}, distanceSquared{};
    };
    struct NearbyCarSelection {
        std::array<NearbyCarSlot, 4> slots{};
        unsigned count{};
    };

    // 00429650. 00429ce0 requests two slots per split-screen listener, four
    // otherwise. Equal distances retain input order, including at the cutoff.
    inline NearbyCarSelection SelectNearbyCars(std::span<NearbyCar const> cars, std::uint32_t followedCar,
                                                int originalPlayerMode, unsigned capacity) {
        if (capacity > 4) throw std::out_of_range("Original nearby-car voice capacity");
        constexpr int AudibleDistance = 75;
        NearbyCarSelection result;
        for (auto const &car : cars) {
            if (!car.id || !car.active || car.excluded || car.distance >= AudibleDistance) continue;
            if (car.playerVehicle && (originalPlayerMode <= 1 || car.id == followedCar)) continue;
            unsigned slot = 0;
            while (slot < result.count && result.slots[slot].distance <= car.distance) ++slot;
            if (slot >= capacity) continue;
            for (unsigned next = capacity - 1; next > slot; --next) result.slots[next] = result.slots[next - 1];
            result.slots[slot] = {car.id, car.distance,
                std::bit_cast<std::int32_t>(std::uint32_t(car.distance) * std::uint32_t(car.distance))};
            if (result.count < capacity) ++result.count;
        }
        return result;
    }
}
