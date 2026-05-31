#include "Config.h"

#include <argparse/argparse.hpp>

namespace OpenNFS {
    void Config::ParseFile(std::ifstream &inStream) {
        CHECK_F(false, "Config load from file not implemented! (yet)");
    }

    void Config::InitFromCommandLine(int const argc, char **argv) {
        argparse::ArgumentParser program("OpenNFS", ONFS_VERSION, argparse::default_arguments::help);
        bool noUi = false;

        // Option name/short name, description, bound variable for parameter
        program.add_argument("--vulkan").help("Use the Vulkan renderer instead of GL default").flag().store_into(vulkanRender);
        program.add_argument("--no-ui").help("Skip the menu and launch directly into a race").flag().store_into(noUi);
        program.add_argument("--no-music").help("Disable race music").flag().store_into(noMusic);
        program.add_argument("--no-sound").help("Disable engine and effect audio").flag().store_into(noSound);
        program.add_argument("--music").help("Play a specific EA ASF music file").store_into(musicFile);
        program.add_argument("--music-volume").help("Music volume from 0 to 1").default_value(0.35).store_into(musicVolume);
        program.add_argument("--weather").help("Use the NFS3/4 track weather conditions").flag().store_into(raceWeather);
        program.add_argument("--night").help("Use the NFS3/4 track night conditions").flag().store_into(raceNight);
        program.add_argument("--automatic").help("Use automatic transmission with original NFS3/4 physics").flag().store_into(automaticTransmission);
        program.add_argument("--hs").help("Enable the NFS4 High Stakes PC Physics model").flag().store_into(hsPhysics);
        program.add_argument("--nfs3-physics").help("Enable the recovered NFS3 PC physics model (NFS3 car and track required)").flag().store_into(nfs3Physics);
        program.add_argument("--nracers", "-r").help("Number of AI Racers to spawn").default_value(DEFAULT_NUM_RACERS).store_into(nRacers);
        program.add_argument("--car", "-c").help("Name of desired car").default_value(DEFAULT_CAR).store_into(car);
        program.add_argument("--carv", "-cv")
            .help("NFS Version containing desired car (NFS_2, NFS_3, NFS_3_PS1, NFS_4, NFS_4_PS1, NFS_5)")
            .default_value(DEFAULT_CAR_NFS_VER)
            .store_into(carTag);
        program.add_argument("--track", "-t").help("Name of desired track").default_value(DEFAULT_TRACK).store_into(track);
        program.add_argument("--trackv", "-tv")
            .help("NFS Version containing desired track (NFS_2, NFS_3, NFS_3_PS1, NFS_4, NFS_4_PS1, NFS_5)")
            .default_value(DEFAULT_TRACK_NFS_VER)
            .store_into(trackTag);
        program.add_argument("--resX", "-x").help("Horizontal screen resolution").default_value(RESOLUTION_NOT_SET).store_into(resX);
        program.add_argument("--resY", "-y").help("Vertical screen resolution").default_value(RESOLUTION_NOT_SET).store_into(resY);
        program.add_argument("--fixup-asset-paths")
            .help("Rename all available NFS files and folders to lowercase so can be consistent for ONFS read on Unix "
                  "systems")
            .flag()
            .store_into(renameAssets);

        try {
            program.parse_args(argc, argv);
            ui = !noUi;
        } catch (std::exception const &err) {
            LOG(WARNING) << err.what() << std::endl;
            LOG(WARNING) << program;
            std::exit(1);
        }
    }
} // namespace OpenNFS
