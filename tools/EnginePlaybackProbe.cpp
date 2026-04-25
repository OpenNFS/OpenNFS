#include "../src/Audio/NFS4/EnginePlayback.h"
#include <chrono>
#include <iostream>
#include <thread>

int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("Usage: EnginePlaybackProbe extracted-car-directory fallback-sfx-directory");
        OpenNFS::NFS4::EnginePlayback engine(argv[1], argv[2]);
        auto const start = std::chrono::steady_clock::now();
        for (unsigned tick = 0; tick < 96; ++tick) {
            engine.Update({800 + int(tick) * 60, 800, 8000, static_cast<std::uint8_t>(tick < 64 ? 255 : 0)});
            std::this_thread::sleep_until(start + std::chrono::microseconds((tick + 1) * 31250));
        }
        auto const audible = engine.AudibleFrames();
        if (audible < 44100 || engine.DroppedUpdates() != 0)
            throw std::runtime_error("Engine sweep produced insufficient audio or dropped controls");
        std::cout << "Engine sweep produced " << audible << " nonzero stereo frames without dropped updates\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
