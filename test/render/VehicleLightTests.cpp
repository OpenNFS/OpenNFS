#include <Shared/CarLights.h>
#include <NFS3/NFS3Loader.h>
#include <NFS4/PC/NFS4Loader.h>
#include <iostream>
#include <limits>
#include <stdexcept>

int main(int argc, char **argv) {
    try {
        LibOpenNFS::Car::MetaData::LampPositions lamps;
        using LibOpenNFS::Shared::ReadFceLamp;
        ReadFceLamp(lamps, ":HFLO", {-1, 0, 2});
        ReadFceLamp(lamps, ":HFRE", {1, 0, 2});
        ReadFceLamp(lamps, ":TRLN", {-1, 0, -2});
        ReadFceLamp(lamps, ":TRRN", {1, 0, -2});
        ReadFceLamp(lamps, "HFLO", {std::numeric_limits<float>::quiet_NaN(), 0, 0});
        ReadFceLamp(lamps, "exhaust", {50, 50, 50});
        if (lamps.frontLeft != glm::vec3(-1, 0, 2) || lamps.frontRight != glm::vec3(1, 0, 2) ||
            lamps.rearLeft != glm::vec3(-1, 0, -2) || lamps.rearRight != glm::vec3(1, 0, -2))
            throw std::runtime_error("Lamp semantics or invalid-marker handling failed");
        if (argc == 3) {
            auto car = std::string(argv[1]) == "nfs3"
                ? LibOpenNFS::NFS3::Loader::LoadCar(argv[2], "lamp-test-car-nfs3")
                : LibOpenNFS::NFS4::Loader::LoadCar(argv[2], "lamp-test-car-nfs4", NFSVersion::NFS_4);
            for (auto const &dummy : car.metadata.dummies) std::cout << "Dummy: " << dummy.name << " " << dummy.position.x << "," << dummy.position.y << "," << dummy.position.z << "\n";
            auto const &positions = car.metadata.lamps;
            if (!positions.frontLeft || !positions.frontRight || !positions.rearLeft || !positions.rearRight)
                throw std::runtime_error("Reference car did not expose all four lamp positions");
        }
        std::cout << "Lamp metadata checks passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
