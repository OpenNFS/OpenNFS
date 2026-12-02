#include "../../src/Audio/StreamingMusic.h"
#include <chrono>
#include <iostream>
#include <thread>

namespace OpenNFS::Tools::Audio {

    int PlayStream(int argc, char **argv) {
        try {
            if (argc != 2)
                throw std::runtime_error("Usage: AudioTool play input.asf");
            OpenNFS::StreamingMusic music({argv[1]}, 0.15f);
            std::this_thread::sleep_for(std::chrono::seconds(3));
            if (!music.Error().empty())
                throw std::runtime_error(music.Error());
            auto const playing = music.PlayedFrames();
            if (playing < 22050)
                throw std::runtime_error("Audio device did not consume queued samples");
            music.SetPaused(true);
            // Allow a callback already in flight to finish before checking pause.
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            auto const paused = music.PlayedFrames();
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            if (music.PlayedFrames() != paused)
                throw std::runtime_error("Pause consumed music samples");
            music.SetPaused(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            if (music.PlayedFrames() <= paused)
                throw std::runtime_error("Resume did not restart sample consumption");
            std::cout << "Device consumed " << music.PlayedFrames() << " frames; pause/resume passed\n";
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
