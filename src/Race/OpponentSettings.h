#pragma once
#include <cstdint>
#include <string>

namespace OpenNFS {
    enum class OpponentMode { SameClass, Mixed, SameCar, SpecificCar };
    struct OpponentSettings {
        OpponentMode mode{OpponentMode::SameClass};
        std::string car;
        std::uint32_t seed{1};
    };
}
