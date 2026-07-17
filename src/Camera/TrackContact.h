#pragma once
#include "../Physics/NFS4/NFS4RoadGeometry.h"
#include <optional>
#include <limits>

namespace OpenNFS {
    // A presentation snapshot; the renderer does not own or query physics.
    struct CameraTrackContact {
        int roadRow{};
        bool coveredPolygon{};
    };

    inline std::optional<CameraTrackContact> CameraContactFromRoad(NFS4::RoadScene const &scene,
                                                                  NFS4::RoadContact const &contact) {
        if (contact.row>=scene.rows.size() || contact.row>static_cast<unsigned>(std::numeric_limits<int>::max()))
            return std::nullopt;
        bool covered=false;
        if (contact.block<scene.blocks.size() && contact.polygon>=0) {
            auto const &polygons=scene.blocks[contact.block].polygons;
            if (static_cast<std::size_t>(contact.polygon)<polygons.size()) {
                constexpr unsigned CoveredPolygon=0x20;
                covered=(polygons[contact.polygon].flags&CoveredPolygon)!=0;
            }
        }
        return CameraTrackContact{static_cast<int>(contact.row),covered};
    }
}
