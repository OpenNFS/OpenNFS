#include "../../src/Audio/NFS4/EnginePlayback.h"
#include <chrono>
#include <iostream>
#include <thread>

namespace OpenNFS::Tools::Audio {

    int CheckEngine(int argc, char **argv) {
        try {
            if (argc != 3 && argc != 4)
                throw std::runtime_error("Usage: AudioTool engine extracted-car-directory fallback-sfx-directory [--pan|--nearby]");
            bool const pan = argc == 4 && std::string(argv[3]) == "--pan";
            bool const nearby = argc == 4 && std::string(argv[3]) == "--nearby";
            if (argc == 4 && !pan && !nearby)
                throw std::runtime_error("Unknown engine probe option");
            OpenNFS::NFS4::EnginePlayback engine(argv[1], argv[2]);
            auto const start = std::chrono::steady_clock::now();
            std::uint64_t stoppedFrames = 0;
            for (unsigned tick = 0; tick < (nearby ? 128u : 96u); ++tick) {
                OpenNFS::NFS4::EngineAudioInput input{800 + int(tick) * 60, 800, 8000, static_cast<std::uint8_t>(tick < 64 ? 255 : 0)};
                input.splitScreen = pan;
                input.playerIndex = tick < 48 ? 0 : 1;
                if (nearby) {
                    for (unsigned rank = 0; rank < input.nearby.size(); ++rank) {
                        input.nearby[rank] = {true, 40 + int(tick % 64), tick < 64 ? int(100 + rank * 50) : 10000,
                                              rank % 2 ? 0xc000 : 0x3fff, tick < 32 ? 70000 : 60000};
                    }
                }
                engine.Update(input);
                std::this_thread::sleep_until(start + std::chrono::microseconds((tick + 1) * 31250));
                if (tick == 95)
                    stoppedFrames = engine.NearbyAudibleFrames();
            }
            auto const audible = engine.AudibleFrames();
            if (audible < 44100 || engine.DroppedUpdates() != 0)
                throw std::runtime_error("Engine sweep produced insufficient audio or dropped controls");
            if (pan && engine.SpatialFrames() < 44100)
                throw std::runtime_error("Panned engine sweep produced insufficient distinct left/right output");
            if (nearby && (stoppedFrames < 44100 || engine.NearbyAudibleFrames() != stoppedFrames))
                throw std::runtime_error("Nearby engines were silent or continued playing after leaving range");
            std::cout << "Engine sweep produced " << audible << " nonzero stereo frames without dropped updates\n";
            if (pan)
                std::cout << engine.SpatialFrames() << " frames had distinct left/right output\n";
            if (nearby)
                std::cout << stoppedFrames << " nearby-engine frames; silence after leaving range verified\n";
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
