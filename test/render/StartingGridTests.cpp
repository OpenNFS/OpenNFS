#include "../../src/Race/StartingGrid.h"
#include "../../src/Race/NFS4/RaceProgress.h"
#include <iostream>

int main() try {
    auto require = [](bool value) { if (!value) throw std::runtime_error("Starting grid regression"); };
    std::vector<LibOpenNFS::TrackVRoad> road(80);
    for (size_t i = 0; i < road.size(); ++i) {
        // Last half is the straight approaching row zero, sampled unevenly.
        float const distance = float(road.size() - i);
        road[i].position = {0, 0, -.03f * distance * distance};
        road[i].normal = {0, 1, 0}; road[i].forward = {0, 0, 1}; road[i].right = {1, 0, 0};
        road[i].leftWall = road[i].rightWall = {8, 0, 0}; road[i].respawn = {};
    }
    road[0].position = {};
    for (unsigned count : {1u, 2u, 7u, 8u, 16u}) {
        auto const grid = OpenNFS::BuildStartingGrid(road, count, 2, 5);
        require(grid.size() == count);
        for (unsigned i = 0; i < count; ++i) {
            require(grid[i].position.z <= -4.499f && grid[i].roadRow < road.size());
            require(glm::distance(grid[i].orientation * glm::vec3(0,0,1), glm::vec3(0,0,1)) < .001f);
            for (unsigned j = 0; j < i; ++j)
                require(std::abs(grid[i].position.x - grid[j].position.x) >= 2.9f ||
                        std::abs(grid[i].position.z - grid[j].position.z) >= 6.9f);
        }
    }
    for (auto &row : road) row.leftWall = row.rightWall = {2,0,0};
    auto const narrow = OpenNFS::BuildStartingGrid(road, 8, 2, 5);
    require(narrow[0].position.x == 0 && narrow[1].position.z < narrow[0].position.z - 6.9f);
    OpenNFS::NFS4::RaceProgress progress{79, 0, 1};
    OpenNFS::NFS4::UpdateLapCrossing(progress, 0, 80, false);
    require(progress.completedLaps == 0 && progress.reverseCrossings == 0);
    std::cout << "Measured grid spacing, narrow roads and initial lap crossing passed\n";
} catch (std::exception const &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
