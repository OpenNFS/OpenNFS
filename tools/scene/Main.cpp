#include "../../src/Loaders/TrackLoader.h"
#include "Scenarios.h"
#include <Shared/FSH/FshArchive.h>
#include <iostream>
#include <map>

int main(int argc, char **argv) {
    using namespace OpenNFS::Tools;
    try {
        if (argc == 2 && std::string(argv[1]) == "--help") {
            std::cout << "Usage: RaceSceneProbe 2|se|2ps1|3|ps1|4 track car road-row day|night output-prefix [scenario] [car-version]\n"
                         "Scenarios: 0..3 (map), grazing, grid, paint, camera0..3, textures, bullet,\n"
                         "  car-select, car-select-no-bias, car-select-cull, car-select-wheels, track-select,\n"
                         "  props, finish-session, start-session, pause-session, sustained-session,\n"
                         "  sustained-driving, skid-cache, ai, fallback-ai, fallback-ai3,\n"
                         "  particles, particle-surfaces, texture-audit\n";
            return 0;
        }
        auto options = SceneOptions::Parse(argc, argv);
        if (!options.mode.empty() && options.mode == "texture-audit") {
            LibOpenNFS::Shared::FshArchive archive;
            if (!archive.Load(options.trackName.c_str()))
                throw std::runtime_error(archive.LastError());
            std::map<uint32_t, unsigned> colours;
            for (auto const &texture : archive.Textures()) {
                auto const pixels = texture.ToRGBA();
                for (size_t p = 0; p < pixels.size(); p += 4)
                    if (pixels[p + 1] > 200 && pixels[p] < 20 && pixels[p + 2] < 20)
                        ++colours[pixels[p] | pixels[p + 1] << 8 | pixels[p + 2] << 16];
            }
            for (auto [colour, count] : colours)
                std::cout << std::hex << colour << std::dec << ": " << count << '\n';
            return 0;
        }
        SceneContext context(options);
        if (RunMenuScenario(context))
            return 0;
        LibOpenNFS::Shared::TrackConditions conditions;
        conditions.night = options.night;
        auto track = OpenNFS::TrackLoader::Load(options.version, options.trackName, conditions);
        if (RunTrackScenario(context, track))
            return 0;
        if (RunSessionScenario(context, track))
            return 0;
        RenderRaceScene(context, track);
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
