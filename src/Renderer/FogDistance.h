#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace OpenNFS::Fog {
    inline int RangeFromDensity(int density) {
        constexpr int MaximumDensity=100, MinimumRangeSteps=1, RangeUnitsPerStep=5;
        auto const steps=std::bit_cast<std::int32_t>(std::uint32_t(MaximumDensity)-std::uint32_t(density));
        return std::clamp(steps,MinimumRangeSteps,MaximumDensity)*RangeUnitsPerStep;
    }

    inline int HorizonScale(float radius,float horizonAmount) {
        float const portion=(1.f-horizonAmount)*radius;
        float const percent=static_cast<float>(double(portion)*.01);
        return static_cast<int>(std::nearbyint(percent));
    }

    inline int ScaledRange(int density,int scale) {
        return std::bit_cast<std::int32_t>(std::uint32_t(RangeFromDensity(density))*std::uint32_t(scale));
    }
}
