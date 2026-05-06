#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <stdexcept>
#include <string>
#include <string_view>

namespace OpenNFS::NFS4 {
    // Original directory-name table at 005ba21c, shared by AI and audio assets.
    inline int OriginalTrackIndex(std::string name) {
        constexpr std::array<std::string_view, 19> Names{
            "hills", "germany", "coastal", "park", "france", "uk", "snowy", "gt1", "gt2", "gt3",
            "hometown", "redrock", "atlantic", "rockypas", "country", "lostcany", "aquatica", "summit", "empire"};
        for (auto &letter : name) letter = char(std::tolower(static_cast<unsigned char>(letter)));
        auto const found = std::find(Names.begin(), Names.end(), name);
        if (found == Names.end()) throw std::invalid_argument("Unknown original NFS4 track: " + name);
        return int(found - Names.begin());
    }
}
