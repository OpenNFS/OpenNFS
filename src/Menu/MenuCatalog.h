#pragma once

#include <fstream>
#include <json/json.hpp>
#include "../Config.h"
#include <Shared/TrackNames.h>

namespace OpenNFS {
    inline bool HasMenuAssetLoader(NFSVersion version) {
        switch (version) {
        case NFSVersion::NFS_2:
        case NFSVersion::NFS_2_SE:
        case NFSVersion::NFS_2_PS1:
        case NFSVersion::NFS_3:
        case NFSVersion::NFS_3_PS1:
        case NFSVersion::NFS_4:
        case NFSVersion::MCO: return true;
        default: return false;
        }
    }

    inline bool HasMenuCarLoader(NFSVersion version) {
        return HasMenuAssetLoader(version);
    }

    // Presentation metadata is keyed by game and asset ID, never by list position.
    inline nlohmann::json const &MenuTracks() {
        static auto const tracks = [] {
            std::ifstream file("../resources/ui/menu/tracks.json");
            return file ? nlohmann::json::parse(file) : nlohmann::json::object();
        }();
        return tracks;
    }

    inline std::string TrackMenuValue(NFSVersion version, std::string const &id,
                                      std::string const &key, std::string const &fallback = "") {
        auto const game = std::string(magic_enum::enum_name(version));
        if (key == "name") {
            static std::map<NFSVersion, std::map<std::string, std::string>> installedNames;
            auto found = installedNames.find(version);
            if (found == installedNames.end())
                found = installedNames.emplace(version, LibOpenNFS::Shared::LoadTrackNames(
                    version, std::filesystem::path(RESOURCE_PATH) / game)).first;
            if (auto name = found->second.find(id); name != found->second.end()) return name->second;
        }
        auto const &tracks = MenuTracks();
        if (!tracks.contains(game) || !tracks[game].contains(id)) return fallback;
        return tracks[game][id].value(key, fallback);
    }
} // namespace OpenNFS
