#include "../../src/Physics/VehicleRenderPose.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

int main() {
    try {
        auto pose=[](float x) {
            OpenNFS::VehicleRenderPose::Transforms result;
            for (unsigned i=0;i<result.size();++i) {
                result[i].setIdentity();
                result[i].setOrigin({x,static_cast<float>(i),0});
            }
            return result;
        };
        auto require=[](bool value) { if (!value) throw std::runtime_error("Vehicle interpolation mismatch"); };
        // A constant-speed car must advance uniformly at display rates both
        // above and below the 64 Hz simulation, including multi-tick frames.
        for (double displayRate : {30.,60.,120.,144.,240.}) {
            OpenNFS::VehicleRenderPose history;
            history.Reset(pose(0));
            double accumulator=0, time=0;
            unsigned tick=0;
            constexpr double step=1./64.;
            for (unsigned frame=0;frame<600;++frame) {
                time+=1./displayRate;
                accumulator+=1./displayRate;
                while (accumulator>=step) {
                    history.Commit(pose(static_cast<float>(++tick*step)));
                    accumulator-=step;
                }
                auto const sample=history.Sample(static_cast<float>(accumulator/step));
                for (unsigned i=0;i<sample.size();++i) {
                    require(std::abs(sample[i].getOrigin().x()-std::max(0.,time-step))<0.00001);
                    require(sample[i].getOrigin().y()==i);
                }
            }
            history.Reset(pose(100));
            require(history.Sample(0.25f)[0].getOrigin().x()==100); // Teleport never sweeps across the track.
            auto rotation=pose(100);
            rotation[0].setRotation(btQuaternion({0,1,0},SIMD_PI/2));
            history.Commit(rotation);
            auto const midpoint=history.Sample(0.5f)[0].getRotation();
            require(std::abs(midpoint.getAngle()-SIMD_PI/4)<0.00001f);
            require(history.Sample(1)[0].getRotation()==rotation[0].getRotation());
        }
        std::cout<<"Vehicle pose cadence, wheel alignment, rotation and reset passed\n";
        return 0;
    } catch (std::exception const &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
