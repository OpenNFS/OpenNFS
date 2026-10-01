#include "../../src/Race/Agents/RoadLocation.h"
#include <NFS3/NFS3Loader.h>
#include <NFS4/PC/NFS4Loader.h>
#include <cmath>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    using namespace OpenNFS;
    auto require = [](bool ok, char const *message) { if (!ok) throw std::runtime_error(message); };
    try {
        std::vector<LibOpenNFS::TrackVRoad> road(64);
        for (unsigned i = 0; i < road.size(); ++i) {
            float const angle = float(i % 32) * 6.2831853f / 32;
            road[i].position = {100.f * std::cos(angle), i < 32 ? 0.f : 2.f, 100.f * std::sin(angle)};
        }
        auto const point = (road[0].position + road[1].position) * .5f;
        require(LocateRoad(road, point + glm::vec3(0, 1.5f, 0), 0) == 0,
                "Lower-deck car must retain its branch even when nearer the upper centreline");
        require(LocateRoad(road, point + glm::vec3(0, 2.5f, 0), 32) == 32, "Upper-deck branch");
        require(LocateRoad(road, point + glm::vec3(0, 2.5f, 0)) == 32, "Global acquisition uses elevation");
        auto const farPoint = (road[48].position + road[49].position) * .5f;
        require(LocateRoad(road, farPoint, 0) == 48, "Large displacement must reacquire");
        require(LocateRoad(road, (road[63].position + road[0].position) * .5f, 62) == 63, "Closing segment");
        require(LocateRoad(road, point, 63) == 0, "Lap boundary");
        require(LocateRoad({}, {}) == 0, "Empty road");
        road[1].position = road[0].position;
        require(LocateRoad(road, road[0].position, 0) == 0, "Duplicate road point");

        if (argc >= 2) {
            auto const track = argc == 3 ? LibOpenNFS::NFS4::Loader::LoadTrack(argv[1]) :
                                          LibOpenNFS::NFS3::Loader::LoadTrack(argv[1]);
            unsigned previous = 0, oldWrongBlock = 0, samples = 0;
            for (unsigned lap = 0; lap < 2; ++lap)
                for (unsigned row = 0; row < track.virtualRoad.size(); ++row)
                    for (float fraction : {.1f, .5f, .9f}) {
                        auto const &a = track.virtualRoad[row];
                        auto const &b = track.virtualRoad[(row + 1) % track.virtualRoad.size()];
                        auto const position = a.position + (b.position - a.position) * fraction + a.normal * .5f;
                        auto const selected = LocateRoad(track.virtualRoad, position, previous);
                        if (selected != row) throw std::runtime_error("Wrong road segment at " + std::to_string(row) +
                                                                     ": selected " + std::to_string(selected));
                        previous = selected;
                        auto const closest = std::min_element(track.trackBlocks.begin(), track.trackBlocks.end(),
                            [&](auto const &x, auto const &y) {
                                return glm::distance(position, x.position) < glm::distance(position, y.position);
                            });
                        oldWrongBlock += row < closest->virtualRoadStartIndex ||
                                         row - closest->virtualRoadStartIndex >= closest->nVirtualRoadPositions;
                        ++samples;
                    }
            std::cout << samples << " asset positions stayed on their connected road; " << oldWrongBlock
                      << " selected another block with the old centre lookup\n";
        }
        std::cout << "Road-location regressions passed\n";
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
