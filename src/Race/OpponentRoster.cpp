#include "OpponentRoster.h"
#include "NFS4/OpponentSelection.h"
#include "../Loaders/CarLoader.h"
#include <algorithm>
#include <random>

namespace OpenNFS {
    OpponentCatalog LoadOpponentCatalog(NFSVersion version) {
        OpponentCatalog result;
        if (version != NFSVersion::NFS_3 && version != NFSVersion::NFS_4) return result;
        auto const path = std::filesystem::path(RESOURCE_PATH) / std::string(magic_enum::enum_name(version)) /
            (version == NFSVersion::NFS_3 ? "gamedata/carmodel" : "data/cars");
        if (!std::filesystem::is_directory(path)) return result;
        for (auto const &entry : std::filesystem::directory_iterator(path)) {
            if (!entry.is_directory() || !std::filesystem::is_regular_file(entry.path()/"car.viv")) continue;
            try {
                if (auto data = CarLoader::LoadCarMenuData(version, entry.path().filename().string())) result.push_back(std::move(data));
            } catch (std::exception const &error) {
                LOG(WARNING) << "Skipping opponent metadata " << entry.path() << ": " << error.what();
            }
        }
        std::ranges::sort(result, {}, [](auto const &car) { return car->id; });
        return result;
    }

    std::vector<std::string> SelectOpponentRoster(OpponentCatalog const &catalog, std::string const &player,
                                                 OpponentSettings const &settings, unsigned count) {
        std::vector<std::string> result;
        if (!count) return result;
        auto const selected = std::ranges::find_if(catalog, [&](auto const &car) { return car->id == player; });
        if (selected == catalog.end() || settings.mode == OpponentMode::SameCar) return std::vector<std::string>(count, player);
        auto const playerIndex = static_cast<int>(selected - catalog.begin());
        std::vector<std::string> pool;
        for (std::size_t index = 0; index < catalog.size(); ++index) {
            auto const &car = *catalog[index];
            bool eligible = car.availableToAI && !car.police;
            if (car.nfsVersion == NFSVersion::NFS_4)
                eligible = NFS4::EligibleOpponent({static_cast<int>(index),car.serial,car.vehicleFlags},
                                                  {0,0,playerIndex,-1,-1});
            if (!eligible) continue;
            if (settings.mode == OpponentMode::SameClass && car.vehicleClass != (*selected)->vehicleClass) continue;
            if (settings.mode == OpponentMode::SpecificCar && car.id != settings.car) continue;
            pool.push_back(car.id);
        }
        if (pool.empty()) return std::vector<std::string>(count, player);
        std::vector<std::uint8_t> uses(pool.size());
        // Selection accepts an external random source. A reproducible host
        // seed replaces the original menu's global seed/table ownership.
        std::mt19937 random(settings.seed);
        for (unsigned i = 0; i < count; ++i)
            result.push_back(pool[NFS4::SelectOpponent(uses, static_cast<std::uint8_t>(random()))]);
        return result;
    }
}
