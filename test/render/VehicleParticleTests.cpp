#include "../../src/Race/VehicleParticles.h"
#include <Shared/ParticleAssets.h>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    try {
        auto require = [](bool value, char const *message) { if (!value) throw std::runtime_error(message); };
        LibOpenNFS::ParticleAssets assets{};
        assets.definitions[6] = {.count=1, .lifetime=8, .interval=0, .lift=1, .size=1, .colour=0xffffffff};
        assets.surfaces[0][1].rubber = true;
        assets.rubberParticle = 6;
        OpenNFS::WheelParticleInput wheel;
        wheel.wheel=2; wheel.surface=1; wheel.touching=true; wheel.slip=.6f;
        OpenNFS::VehicleParticles system(assets);
        wheel.slip=.5f; system.Emit(0,wheel);
        require(system.ActiveCount() == 0, "Smoke threshold is strict");
        wheel.slip=.6f; system.Emit(1,wheel);
        require(system.ActiveCount() == 0, "Emission uses the 32 Hz clock");
        system.Emit(0, wheel);
        require(system.ActiveCount() == 1, "Rear-wheel slip emits smoke while stationary");
        wheel.wheel=0; system.Emit(0,wheel);
        wheel.wheel=2; wheel.touching=false; system.Emit(0,wheel);
        require(system.ActiveCount() == 1, "Front or airborne wheels do not emit launch smoke");
        for (unsigned tick=0; tick<16; ++tick) system.Advance(tick);
        require(system.ActiveCount() == 0, "Particles expire on the 32 Hz clock");
        wheel.touching=true;
        for (unsigned i=0; i<1000; ++i) system.Emit(0,wheel);
        require(system.ActiveCount() == OpenNFS::VehicleParticles::Capacity, "Particle pool remains bounded");
        if (argc == 2) {
            for (auto version : {NFSVersion::NFS_3, NFSVersion::NFS_4}) {
                auto const path=std::filesystem::path(argv[1])/(version==NFSVersion::NFS_3 ? "NFS_3/gamedata" : "NFS_4/data");
                for (bool night : {false,true}) {
                    auto source=LibOpenNFS::Shared::LoadVehicleParticles(path,version,night);
                    for (unsigned type : {1u,2u,4u,5u,6u,10u,11u,12u}) {
                        auto const &image=source.images[type];
                        require(image.rgba.size()==image.width*image.height*4 && !image.rgba.empty(), "Original surface sprite decoded");
                        bool transparent=false, visible=false;
                        for (size_t i=3;i<image.rgba.size();i+=4) { transparent|=image.rgba[i]<255; visible|=image.rgba[i]>0; }
                        require(transparent && visible,"Sprite contains visible artwork and transparent background");
                    }
                    OpenNFS::VehicleParticles actual(source);
                    wheel={}; wheel.wheel=2; wheel.surface=4; wheel.touching=true; wheel.speed=20; wheel.velocity={0,0,20};
                    actual.Emit(0,wheel);
                    require(actual.ActiveCount()==source.definitions[12].count,"Leaf surface emits original leaf type above speed threshold");
                    require(actual.Particles()[0].type==12,"Leaves are not replaced with generic dust");
                    OpenNFS::VehicleParticles belowThreshold(source);
                    wheel.speed=5;
                    belowThreshold.Emit(0,wheel);
                    require(belowThreshold.ActiveCount()==0,"Leaves require speed above five metres per second");
                    wheel.speed=20;
                    OpenNFS::VehicleParticles wet(source);
                    wheel.weather=1; wheel.surface=1;
                    wet.Emit(0,wheel);
                    require(wet.ActiveCount()==source.definitions[10].count && wet.Particles()[0].type==10,"Wet asphalt emits spray");
                    OpenNFS::VehicleParticles launch(source);
                    wheel.weather=0; wheel.speed=0; wheel.velocity={}; wheel.slip=1;
                    launch.Emit(0,wheel);
                    require(launch.ActiveCount()==source.definitions[6].count && launch.Particles()[0].type==6,
                            "Original dry-road profile emits smoke during a spinning launch");
                    std::cout << "Original day/night surface effects passed for " << (version==NFSVersion::NFS_3?3:4) << '\n';
                }
            }
        }
        std::cout << "Vehicle particle emission, expiry and capacity passed\n";
    } catch (std::exception const &error) { std::cerr<<error.what()<<'\n';return 1; }
}
