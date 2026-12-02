#include "../../src/Audio/NFS3/RainPlayback.h"
#include <iostream>

namespace OpenNFS::Tools::Audio {

    int CheckRain(int argc, char **argv) {
        try {
            if (argc != 2 && argc != 3)
                throw std::runtime_error("Usage: AudioTool rain rain.bnk [hs]");
            if (argc == 3 && std::string(argv[2]) != "hs")
                throw std::runtime_error("Unknown rain game");
            OpenNFS::NFS3::RainPlayback rain{LibOpenNFS::Shared::EaSoundBank(argv[1]),
                                             argc == 3 ? OpenNFS::RainGame::HighStakes : OpenNFS::RainGame::NFS3};
            std::array<float, 2048> block;
            auto silent = [&] { return std::all_of(block.begin(), block.end(), [](float v) { return v == 0; }); };
            rain.Render(block);
            if (!silent())
                throw std::runtime_error("Rain starts before intensity is set");
            rain.SetIntensity(100);
            unsigned audibleBlocks = 0;
            for (unsigned i = 0; i < 500; ++i) {
                rain.Render(block);
                if (!silent())
                    ++audibleBlocks;
                for (float sample : block)
                    if (!std::isfinite(sample))
                        throw std::runtime_error("Nonfinite rain output");
            }
            if (audibleBlocks != 500)
                throw std::runtime_error("Rain loop does not sustain playback");
            rain.SetIntensity(0);
            rain.Render(block);
            if (!silent())
                throw std::runtime_error("Rain bed remains audible at zero intensity");
            for (unsigned sample = 0; sample < 4; ++sample) {
                if (!rain.PlayImpact(sample, 119, 0x3fff))
                    throw std::runtime_error("Impact command rejected");
                rain.Render(block);
                if (silent())
                    throw std::runtime_error("Stopping ambience also stopped impact effects");
                for (unsigned i = 0; i < 100; ++i)
                    rain.Render(block);
                if (!silent())
                    throw std::runtime_error("Impact voice does not finish");
            }
            rain.SetIntensity(25);
            rain.Render(block);
            if (silent())
                throw std::runtime_error("Rain does not restart after leaving shelter");
            std::cout << "Rain ambience: " << audibleBlocks << " audible blocks; shelter stop, impact independence and restart passed\n";
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
