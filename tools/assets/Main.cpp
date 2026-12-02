#include "../CommandLine.h"
#include "Commands.h"

int main(int argc, char **argv) {
    using namespace OpenNFS::Tools;
    constexpr Command commands[]{
        {"nfs2-track", "nfs2-track track-base-path 2|se", Assets::CheckNFS2Track},
        {"track-effects", "track-effects track-directory [4]", Assets::CheckTrackEffects},
        {"nfs4-car", "nfs4-car car-directory extraction-directory", Assets::CheckNFS4Car},
    };
    return RunCommands(argc, argv, commands);
}
