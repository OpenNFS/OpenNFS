#include "../../src/Camera/NFS3/CanView.h"
#include <Shared/CAN/CanFile.h>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    using namespace OpenNFS::NFS3;
    try {
        auto require = [](bool value, char const *message) { if (!value) throw std::runtime_error(message); };
        CanPose pose{{2.f, 3.f, 4.f}, {1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f}};
        glm::vec3 const car{10.f, 20.f, 30.f};
        auto view = MakeCanView(pose, car);
        require(view.position == glm::vec3(8.f, 23.f, 34.f), "CAN offset must be relative to car with reflected X");
        require(glm::length(glm::vec3(view.matrix * glm::vec4(view.position, 1.f))) < .00001f,
                "camera position maps to view origin");
        require(glm::determinant(glm::mat3(view.matrix)) == 1.f, "view must not mirror the image");
        auto const target = view.matrix * glm::vec4(car, 1.f);
        require(target == glm::vec4(-2.f, -4.f, -3.f, 1.f), "CAN screen axes");
        pose.basis[0] = .5f;
        require(glm::determinant(glm::mat3(MakeCanView(pose, car).matrix)) == .5f,
                "do not normalize the original quaternion interpolation");
        std::size_t samples = 0;
        if (argc == 2) for (auto const &file : std::filesystem::recursive_directory_iterator(argv[1])) {
            if (!file.is_regular_file() || file.path().extension() != ".can" ||
                file.path().filename().string().starts_with("._")) continue;
            LibOpenNFS::Shared::CanFile clip;
            require(LibOpenNFS::Shared::CanFile::Load(file.path().string(), clip), "load CAN asset");
            if (clip.animPoints.size() < 2) continue;
            std::vector<CanKeyframe> frames;
            for (auto const &point : clip.animPoints)
                frames.push_back({{point.pt.x, point.pt.y, point.pt.z}, {point.od1, point.od2, point.od3, point.od4}});
            auto const end = (frames.size() - 1) * CanFrameTicks(clip.ticksPerFrame);
            for (unsigned tick = 0; tick < end; ++tick) {
                require(SampleCan(frames, clip.ticksPerFrame, tick, false, pose), "sample active clip");
                view = MakeCanView(pose, car);
                require(std::isfinite(glm::determinant(view.matrix)), "finite asset view");
                require(glm::determinant(glm::mat3(view.matrix)) > 0.f, "asset view must not flip handedness");
                require(glm::length(glm::vec3(view.matrix * glm::vec4(view.position, 1.f))) < .0001f,
                        "asset camera maps to view origin");
                ++samples;
            }
        }
        std::cout << "CAN view conversion passed; " << samples << " asset samples\n";
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
