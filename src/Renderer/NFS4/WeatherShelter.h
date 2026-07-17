#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    using WeatherVector = std::array<float,3>;

    inline float WeatherDot(WeatherVector const &a, WeatherVector const &b) {
        float const x=a[0]*b[0], y=a[1]*b[1], z=a[2]*b[2];
        return z+(y+x); // 005470c0, with single-precision intermediates.
    }

    // 00439b00 looks two rows along the camera heading, wrapping at the seam.
    inline int WeatherShelterRow(WeatherVector const &direction, WeatherVector const &roadForward,
                                 int row, int count, bool reverse) {
        if (count<3 || row<0 || row>=count) throw std::out_of_range("Weather shelter road row");
        float const heading=WeatherDot(direction,roadForward);
        bool const backwards=reverse ? heading>0 : heading<0;
        constexpr int LookaheadRows=2;
        row+=backwards ? -LookaheadRows : LookaheadRows;
        if (row<0) row+=count;
        else if (row>=count) row-=count;
        return row;
    }

    // 004399d0 uses the selected lookahead row for BOTH centre and side flags.
    // Unlike NFS3, a zero side flag does not fall back to the opposite side.
    inline bool WeatherSheltered(WeatherVector const &camera, WeatherVector const &roadCentre,
                                WeatherVector const &roadRight, std::uint8_t left, std::uint8_t right,
                                bool coveredCollisionPolygon=false) {
        WeatherVector offset{camera[0]-roadCentre[0],camera[1]-roadCentre[1],camera[2]-roadCentre[2]};
        constexpr std::uint8_t CoveredRoadSide=2;
        bool const roadCovered=(WeatherDot(offset,roadRight)>0 ? right : left)==CoveredRoadSide;
        // 00439ab0 also accepts bit 0x20 of the actor's current collision polygon.
        return roadCovered || coveredCollisionPolygon;
    }
}
