#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    namespace OpponentFlags {
        constexpr std::uint32_t Bonus = 0x01;
        constexpr std::uint32_t Restricted = 0x04;
        constexpr std::uint32_t Traffic = 0x08;
        constexpr std::uint32_t Police = 0x10;
        constexpr std::uint32_t Convertible = 0x20;
        constexpr std::uint32_t Downloaded = 0x40;
    }

    struct OpponentCandidate {
        int index{}, serial{};
        std::uint32_t flags{};
    };
    struct OpponentEligibility {
        int gameMode{}, playerMode{};
        int firstPlayer{-1}, secondPlayer{-1}, trafficCar{-1};
    };

    // Original 0x00474540, with menu globals supplied by the race setup owner.
    inline bool EligibleOpponent(OpponentCandidate car, OpponentEligibility race) {
        using namespace OpponentFlags;
        if (car.flags & (Police | Traffic) || car.index == race.trafficCar) return false;
        if (race.gameMode == 3 && (car.flags & Convertible)) return false;
        bool const registered = car.serial < 50;
        bool const unrestricted = !(car.flags & (Restricted | Bonus));
        if (registered && unrestricted && !(car.flags & Downloaded)) return true;
        if (race.playerMode != 0 && race.playerMode != 1) return false;
        if (registered && unrestricted && (car.flags & Downloaded)) return true;
        return car.index == race.firstPlayer || (race.playerMode == 1 && car.index == race.secondPlayer);
    }

    // Original 0x004c2cc0: choose the least-used entry, starting the cyclic
    // search at the race's random byte. Counters wrap as unsigned bytes.
    // The caller owns one history per selection category, keeping this policy
    // independent of catalog order, race state and the random source.
    inline std::size_t SelectOpponent(std::span<std::uint8_t> uses, std::uint8_t randomByte) {
        if (uses.empty()) throw std::invalid_argument("Empty opponent pool");
        auto const least = *std::min_element(uses.begin(), uses.end());
        std::size_t index = randomByte % uses.size();
        while (uses[index] != least) index = (index + 1) % uses.size();
        ++uses[index];
        return index;
    }
}
