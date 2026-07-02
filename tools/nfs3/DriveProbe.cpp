// Optional headless integration runner. Requires the user's local game assets;
// nothing from those assets is included in the repository.
#include "NFS3CarpAdapter.h"
#include "NFS3Simulation.h"
#include "NFS3TrackAdapter.h"
#include "../../src/Race/NFS3/SkidMarkSimulation.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include <NFS3/NFS3Loader.h>
#include <cmath>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 4 && argc != 5) {
        std::cerr << "Usage: NFS3DriveProbe car-directory extraction-directory track-directory [--skids]\n";
        return 2;
    }
    try {
        namespace Physics = OpenNFS::NFS3;
        bool const skids = argc == 5 && std::string(argv[4]) == "--skids";
        if (argc == 5 && !skids) throw std::runtime_error("Unknown probe option");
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
        std::array<OpenNFS::NFS4::WheelMarkTrail, 4> trails;
        std::array<glm::vec3, 4> dimensions;
        std::array<char const *, 4> const names{"High Front Left Wheel Part", "High Front Right Wheel Part",
                                               "High Rear Right Wheel Part", "High Rear Left Wheel Part"};
        for (unsigned wheel = 0; wheel < 4; ++wheel) {
            dimensions[wheel] = {.18f, .19f, .19f};
            for (auto const &mesh : car.metadata.meshes) {
                if (mesh.name.find(names[wheel]) == std::string::npos || mesh.m_vertices.empty()) continue;
                auto minimum = mesh.m_vertices.front(), maximum = minimum;
                for (auto const &vertex : mesh.m_vertices) { minimum = glm::min(minimum, vertex); maximum = glm::max(maximum, vertex); }
                dimensions[wheel] = (maximum - minimum) * .5f;
            }
        }
        std::vector<OpenNFS::NFS4::SkidMarks::BlockMarks> marks(track.trackBlocks.size());
        OpenNFS::NFS4::MusicRandom random;
        std::size_t emitted = 0, stored = 0;
        std::cout << "tick,x,y,z,vx,vy,vz,rpm,gear,row,surface,airborne\n";
        for (int tick = 0; tick < 1280; ++tick) {
            bool const turning = skids && tick >= 320 && tick < 640;
            simulation.Tick({static_cast<std::uint8_t>(tick < 640 ? 255 : 0), static_cast<std::uint8_t>(tick >= 640 ? 255 : 0), turning ? 64 : 0}, 2,
                            turning);
            if (skids) {
                for (unsigned wheel = 0; wheel < 4; ++wheel) {
                    auto quad = Physics::SampleWheelMark(simulation, wheel, dimensions[wheel], trails[wheel]);
                    if (!quad) continue;
                    ++emitted;
                    auto const row = simulation.WheelContacts()[wheel].row;
                    for (std::size_t block = 0; block < track.trackBlocks.size(); ++block) {
                        auto const &source = track.trackBlocks[block];
                        if (row < source.virtualRoadStartIndex || row >= source.virtualRoadStartIndex + source.nVirtualRoadPositions) continue;
                        auto origin = source.position; origin.x = -origin.x;
                        stored += marks[block].Add(*quad, origin, random);
                        break;
                    }
                }
            }
            auto const &p = simulation.Position();
            auto const &s = simulation.State();
            if (!std::isfinite(p.x + p.y + p.z + s.motion.velocity.x + s.motion.velocity.y + s.motion.velocity.z))
                throw std::runtime_error("Non-finite simulation output");
            if ((tick % 64) == 0)
                std::cout << tick << ',' << p.x << ',' << p.y << ',' << p.z << ',' << s.motion.velocity.x << ',' << s.motion.velocity.y
                          << ',' << s.motion.velocity.z << ',' << s.powertrain.rpm << ',' << s.powertrain.gear << ','
                          << simulation.Contact().row << ',' << simulation.Contact().surface << ',' << simulation.Airborne() << '\n';
        }
        if (skids) {
            std::cout << "skids_emitted=" << emitted << " stored=" << stored << '\n';
            if (!stored) throw std::runtime_error("Driving produced no stored marks");
        }
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
