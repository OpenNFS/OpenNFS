#include "CarMenuData.h"

namespace OpenNFS {
    CarMenuData::CarMenuData(NFSVersion _nfsVersion, std::string const &carId) : nfsVersion(_nfsVersion), id(carId), carName(carId) {
    }

    bool CarMenuData::LoadMenuData(LibOpenNFS::NFS3::FedataFile &fedataFile) {
        carName = fedataFile.carName;
        vehicleClass = fedataFile.vehicleClass;
        serial = fedataFile.serial;
        availableToAI = fedataFile.isAvailableToAi;
        police = fedataFile.isPolice;
        bonus = fedataFile.isBonus;
        colorNames = fedataFile.primaryColourNames;

        return true;
    }

    bool CarMenuData::LoadMenuData(LibOpenNFS::NFS4::FedataFile &fedataFile) {
        carName = fedataFile.menuName;
        vehicleClass = fedataFile.vehicleClass;
        vehicleFlags = fedataFile.vehicleFlags;
        serial = fedataFile.serial;
        colorNames = fedataFile.primaryColourNames;

        return true;
    }

} // namespace OpenNFS
