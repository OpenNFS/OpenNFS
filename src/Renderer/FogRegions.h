#pragma once
#include <array>
#include <cstdint>
#include <span>
#include "../../lib/LibOpenNFS/Shared/HRZ/TrackFog.h"

namespace OpenNFS::Fog {
    using FogSample=LibOpenNFS::Shared::FogSample;
    using FogRegion=LibOpenNFS::Shared::FogRegion;
    enum class ZeroDensityRegions { Include, Ignore };

    // 00478e10 selects the first inclusive region, then truncates each
    // interpolated component. Adjacent regions therefore retain file priority
    // at their shared boundary. The caller supplies the camera's road slice.
    inline FogSample EvaluateFogRegions(int slice,FogSample fallback,std::span<FogRegion const> regions,
                                       ZeroDensityRegions zeroDensity=ZeroDensityRegions::Include) {
        for (auto const &region : regions) {
            // High Stakes treats all-zero region records as unused slots.
            if (zeroDensity==ZeroDensityRegions::Ignore && region.start.density==0 &&
                region.centre.density==0 && region.end.density==0) continue;
            if (slice<region.startSlice || slice>region.endSlice) continue;
            FogSample const *endpoint;
            float weight;
            if (slice<region.centreSlice && region.centreSlice!=region.startSlice) {
                endpoint=&region.start;
                weight=float(region.centreSlice-slice)/float(region.centreSlice-region.startSlice);
            } else if (slice>region.centreSlice && region.endSlice!=region.centreSlice) {
                endpoint=&region.end;
                weight=float(slice-region.centreSlice)/float(region.endSlice-region.centreSlice);
            } else return region.centre;
            float const centreWeight=1.f-weight;
            FogSample result;
            for (unsigned i=0;i<3;++i)
                result.colour[i]=static_cast<std::uint8_t>(endpoint->colour[i]*weight+region.centre.colour[i]*centreWeight);
            result.density=static_cast<int>(endpoint->density*weight+region.centre.density*centreWeight);
            return result;
        }
        return fallback;
    }
}
