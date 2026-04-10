#pragma once

#include "AIRaceSimulation.h"
#include <NFS4/PC/SpeedFile.h>
#include <cctype>
#include <string>
#include <string_view>

namespace OpenNFS::NFS4 {
    // Executable directory-name table at 0x005ba21c. These indices also select
    // the original track-specific driving policies.
    inline int OriginalTrackIndex(std::string name) {
        constexpr std::array<std::string_view,19> names{
            "hills","germany","coastal","park","france","uk","snowy","gt1","gt2","gt3",
            "hometown","redrock","atlantic","rockypas","country","lostcany","aquatica","summit","empire"};
        for (auto &letter : name) letter = char(std::tolower(static_cast<unsigned char>(letter)));
        auto const found = std::find(names.begin(),names.end(),name);
        if (found == names.end()) throw std::invalid_argument("Unknown original NFS4 track: " + name);
        return int(found-names.begin());
    }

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
