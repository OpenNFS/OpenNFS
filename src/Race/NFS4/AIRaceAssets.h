#pragma once

#include "AIRaceSimulation.h"
#include "../../Scene/NFS4TrackIdentity.h"
#include <NFS4/PC/SpeedFile.h>
#include <cctype>
#include <string>
#include <string_view>

namespace OpenNFS::NFS4 {
    inline AIRaceProfile RaceProfileFromTrack(LibOpenNFS::NFS4::SpeedFile const &source,
                                              RoadScene const &road, bool reversed) {
        AIRaceProfile profile;
        if (source.lanes.size()!=road.rows.size() || source.packedSpeeds.size()!=(road.rows.size()+1)/2)
            throw std::invalid_argument("Incomplete NFS4 track AI profile");
        profile.lanes = source.lanes;
        profile.speeds = source.packedSpeeds;
        profile.offsets.reserve(road.rows.size());
        // RoadsFromTrack already handles original full and legacy profiles.
        for (auto const &row : road.rows)
            profile.offsets.push_back(reversed ? row.reverseRecoveryOffset : row.forwardRecoveryOffset);
        return profile;
    }
}
