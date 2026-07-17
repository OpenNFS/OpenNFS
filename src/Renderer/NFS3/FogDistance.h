#pragma once
#include <optional>
#include "../FogDistance.h"

namespace OpenNFS::NFS3 {
    // Original 00470ad0/00472158. A zero request leaves the previous driver
    // state intact; disabling fog sends the reset range only once. The modern
    // executable patches this routine, so it is not an interchangeable oracle.
    class FogDistance {
      public:
        static constexpr int DisabledDensity = -1;

        std::optional<int> SetDensity(int requestedDensity, bool enabled) {
            int const density = enabled ? requestedDensity :
                (m_density == DisabledDensity ? 0 : DisabledDensity);
            if (density == 0) return std::nullopt;
            m_density = density;
            return Range(density);
        }

        int Density() const { return m_density; }

        // 0047a88e: x87 single-precision arithmetic and nearest-even FISTP.
        static int SkyScale(float radius, float horizonAmount) {
            return Fog::HorizonScale(radius,horizonAmount);
        }

        // 00470b20, called for the sky before restoring the world range.
        static int ScaledRange(int density, int scale) {
            return Fog::ScaledRange(density,scale);
        }

        static int Range(int density) {
            return Fog::RangeFromDensity(density);
        }

      private:
        int m_density{DisabledDensity};
    };
}
