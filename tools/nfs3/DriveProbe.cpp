// Optional headless integration runner. Requires the user's local game assets;
// nothing from those assets is included in the repository.
#include "NFS3CarpAdapter.h"
#include "NFS3Simulation.h"
#include "NFS3TrackAdapter.h"
#include <NFS3/NFS3Loader.h>
#include <cmath>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 4) {
        std::cerr << "Usage: NFS3DriveProbe car-directory extraction-directory track-directory\n";
        return 2;
    }
    try {
        namespace Physics = OpenNFS::NFS3;
        auto const car = LibOpenNFS::NFS3::Loader::LoadCar(argv[1], argv[2]);
        auto const track = LibOpenNFS::NFS3::Loader::LoadTrack(argv[3]);
        auto const roads = std::make_shared<std::vector<Physics::RoadRow>>(Physics::RoadsFromTrack(*track.nfs3Collision));
        auto const &half = car.metadata.nfs3ModelHalfSize;
        auto body = Physics::PrepareBody(car.physicsData.mass, {half.x, half.y, half.z});
        body.suspensionStiffness = car.physicsData.originalSuspensionStiffness;
        Physics::Simulation simulation(Physics::ParametersFromCarp(car.physicsData, Physics::Transmission::Manual, body.inverseYawInertia),
                                       body, roads);
        auto const &start = roads->at(0);
        Physics::Vector3 const position{start.center[0] / 65536.0f, start.center[1] / 65536.0f + half.y, start.center[2] / 65536.0f};
        simulation.Reset(position, start.frame);
        std::cout << "tick,x,y,z,vx,vy,vz,rpm,gear,row,surface,airborne\n";
        for (int tick = 0; tick < 1280; ++tick) {
            simulation.Tick({static_cast<std::uint8_t>(tick < 640 ? 255 : 0), static_cast<std::uint8_t>(tick >= 640 ? 255 : 0), 0}, 2,
                            false);
            auto const &p = simulation.Position();
            auto const &s = simulation.State();
            if (!std::isfinite(p.x + p.y + p.z + s.motion.velocity.x + s.motion.velocity.y + s.motion.velocity.z))
                throw std::runtime_error("Non-finite simulation output");
            if ((tick % 64) == 0)
                std::cout << tick << ',' << p.x << ',' << p.y << ',' << p.z << ',' << s.motion.velocity.x << ',' << s.motion.velocity.y
                          << ',' << s.motion.velocity.z << ',' << s.powertrain.rpm << ',' << s.powertrain.gear << ','
                          << simulation.Contact().row << ',' << simulation.Contact().surface << ',' << simulation.Airborne() << '\n';
        }
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
