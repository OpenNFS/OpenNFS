#pragma once

#include "WeatherDensity.h"
#include "../../Physics/NFS3/NFS3RoadGeometry.h"
#include <stdexcept>

namespace OpenNFS::NFS3 {
    struct WeatherShelterQuery {
        int row{};
        bool rightSide{};
    };
    // 00420d60, after the camera's cached road-row lookup (004217e0).
    // Direction vectors retain the signed bytes from COL, not normalized floats.
    inline WeatherShelterQuery QueryWeatherShelter(Vector3 camera, Vector3 direction,
        FixedVector3 const &roadCentre, std::array<std::int8_t,3> const &roadRight,
        std::array<std::int8_t,3> const &roadForward, int row, int rowCount, bool reverse) {
        if (rowCount < 3 || row < 0 || row >= rowCount) throw std::out_of_range("Weather shelter road row");
        auto const position=ToFixed(camera), forward=ToFixed(direction);
        int lateral=0, heading=0;
        constexpr int kDirectionByteToFixed = 512;
        for (unsigned axis=0;axis<3;++axis) {
            lateral=WeatherAdd(lateral,FixedMultiply(WeatherSubtract(position[axis],roadCentre[axis]),
                                                    int(roadRight[axis])*kDirectionByteToFixed));
            heading=WeatherAdd(heading,FixedMultiply(forward[axis],int(roadForward[axis])));
        }
        bool const backwards=(!reverse && heading<0) || (reverse && heading>0);
        constexpr int kLookaheadRows = 2;
        row += backwards ? -kLookaheadRows : kLookaheadRows;
        if (row<0) row+=rowCount;
        else if (row>=rowCount) row-=rowCount;
        return {row,lateral>0};
    }
    inline bool WeatherSheltered(std::uint8_t flags, bool rightSide) {
        unsigned const primary=rightSide ? flags&15 : flags>>4;
        unsigned const fallback=rightSide ? flags>>4 : flags&15;
        constexpr unsigned kCoveredRoadSide = 2;
        return (primary ? primary : fallback)==kCoveredRoadSide;
    }
}
