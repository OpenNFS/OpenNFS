#include "../../src/Audio/NFS3/RaceMusic.h"
#include <Shared/Audio/EaAudioStream.h>
#include <chrono>
#include <iostream>
#include <set>
#include <thread>

namespace OpenNFS::Tools::Audio {

    int CheckNFS3Music(int argc, char **argv) {
        try {
            if (argc < 2 || argc > 3)
                throw std::runtime_error("Usage: AudioTool nfs3-music song.mus [--play]");
            std::filesystem::path music(argv[1]), map = music;
            map.replace_extension(".map");
            auto const graph = LibOpenNFS::Shared::MusicSequence::Load(map);
            std::vector<std::int16_t> samples;
            std::uint64_t totalFrames = 0;
            for (auto const &section : graph.sections) {
                LibOpenNFS::Shared::EaAudioStream stream(music, section.offset);
                std::uint64_t frames = 0;
                while (stream.ReadBlock(samples))
                    frames += samples.size() / 2;
                if (!frames || frames != stream.Format().sampleFrames)
                    throw std::runtime_error("Incomplete section decode");
                totalFrames += frames;
            }
            std::set<std::vector<std::uint64_t>> paths;
            for (unsigned level : {0u, 50u, 100u}) {
                auto intensity = std::make_shared<std::atomic<unsigned>>(level);
                auto select = OpenNFS::NFS3::RaceMusicSelection(music, intensity);
                std::vector<std::uint64_t> path;
                for (unsigned i = 0; i < 64; ++i)
                    path.push_back(select().offset);
                paths.insert(std::move(path));
            }
            if (paths.size() < 2)
                throw std::runtime_error("Intensity does not change the section sequence");
            std::cout << graph.sections.size() << " sections, " << totalFrames << " decoded frames, " << paths.size()
                      << " distinct intensity paths\n";
            if (argc == 3) {
                if (std::string(argv[2]) != "--play")
                    throw std::runtime_error("Unknown option");
                auto intensity = std::make_shared<std::atomic<unsigned>>(0);
                auto transitions = std::make_shared<std::atomic<unsigned>>(0);
                auto select = OpenNFS::NFS3::RaceMusicSelection(music, intensity);
                OpenNFS::StreamingMusic player(
                    OpenNFS::StreamingMusic::SegmentSelection{[select = std::move(select), transitions]() mutable {
                        ++*transitions;
                        return select();
                    }});
                for (unsigned level : {0u, 100u, 50u}) {
                    intensity->store(level);
                    std::this_thread::sleep_for(std::chrono::seconds(8));
                    if (!player.Error().empty())
                        throw std::runtime_error(player.Error());
                }
                std::cout << "Device consumed " << player.PlayedFrames() << " frames across " << transitions->load() << " sections\n";
                if (player.PlayedFrames() < 441000 || transitions->load() < 3)
                    throw std::runtime_error("Insufficient playback or section transitions");
            }
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
