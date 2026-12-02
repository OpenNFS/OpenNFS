#include "../../src/Audio/SkidPlayback.h"
#include <iostream>

namespace OpenNFS::Tools::Audio {

    int CheckSkid(int argc, char **argv) {
        try {
            if (argc != 2)
                throw std::runtime_error("Usage: AudioTool skid gen.bnk");
            OpenNFS::SkidPlayback source(argv[1], 8);
            std::vector<float> samples(2048);
            source.Render(samples);
            for (float sample : samples)
                if (sample != 0.f)
                    throw std::runtime_error("Skid sounds before slip input");
            source.Update(0, 1.f, 0.f, 0.f);
            double energy = 0;
            for (unsigned block = 0; block < 100; ++block) {
                source.Render(samples);
                for (float sample : samples) {
                    if (!std::isfinite(sample) || std::abs(sample) > 1.f)
                        throw std::runtime_error("Invalid skid PCM");
                    energy += sample * sample;
                }
            }
            if (energy < .01)
                throw std::runtime_error("Silent skid loop");
            source.Update(0, 0.f, 0.f, 0.f);
            for (unsigned block = 0; block < 40; ++block)
                source.Render(samples);
            for (float sample : samples)
                if (sample != 0.f)
                    throw std::runtime_error("Skid sound remains after grip returns");
            source.Update(0, 1.f, 100.f, 0.f);
            source.Render(samples);
            for (float sample : samples)
                if (sample != 0.f)
                    throw std::runtime_error("Distant skid remains audible");
            std::cout << "Skid loop: silence, slip, release and distance verified; energy " << energy << '\n';
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
