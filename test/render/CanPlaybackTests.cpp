#include "../../src/Camera/NFS3/CanPlayback.h"
#include <iostream>
#include <stdexcept>

using namespace OpenNFS::NFS3;

int main() {
    try {
        auto require = [](bool value, char const *message) { if (!value) throw std::runtime_error(message); };
        std::array<CanKeyframe, 2> frames{{{{0, 0, 0}, {0, 0, 0, 16384}},
                                          {{655360, 0, 0}, {0, 0, 0, 16384}}}};
        CanPose pose;
        require(SampleCan(frames, 6, 3, false, pose) && pose.position[0] == 5.f,
                "halfway between camera keyframes");
        require(pose.basis[0] == 1.f && pose.basis[4] == 1.f && pose.basis[8] == 1.f, "identity orientation");
        require(!SampleCan(frames, 6, 6, false, pose) && pose.position[0] == 5.f,
                "finished playback leaves the previous pose intact");
        require(SampleCan(frames, 6, 6, true, pose) && pose.position[0] == 0.f, "loop wraps at the last keyframe");
        require(CanFrameTicks(0) == 6 && CanFrameTicks(401) == 6 && CanFrameTicks(400) == 400,
                "original interval limits");
        frames[0].quaternion = {16384, 0, 0, 0};
        frames[1].quaternion = {0, 0, 0, 16384};
        require(SampleCan(frames, 6, 3, false, pose) && pose.basis[4] == .5f && pose.basis[5] == .5f,
                "original quaternion blend is not normalized");
        bool rejected = false;
        try { (void)SampleCan(std::span{frames}.first(1), 6, 0, false, pose); }
        catch (std::invalid_argument const &) { rejected = true; }
        require(rejected, "missing keyframe interval rejected");
        std::cout << "CAN playback boundaries passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
