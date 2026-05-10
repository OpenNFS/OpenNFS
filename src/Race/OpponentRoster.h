#pragma once
#include "../Menu/CarMenuData.h"
#include "OpponentSettings.h"
#include <memory>

namespace OpenNFS {
    using OpponentCatalog = std::vector<std::shared_ptr<CarMenuData>>;
    OpponentCatalog LoadOpponentCatalog(NFSVersion version);
    std::vector<std::string> SelectOpponentRoster(OpponentCatalog const &catalog, std::string const &player,
                                                 OpponentSettings const &settings, unsigned count);
}
