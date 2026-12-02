#include "../CommandLine.h"
#include "Commands.h"

int main(int argc, char **argv) {
    using namespace OpenNFS::Tools;
    constexpr Command commands[]{
        {"decode", "decode input.asf [output.s16le]", Audio::DecodeStream},
        {"play", "play input.asf", Audio::PlayStream},
        {"bank", "bank bank.bnk [PCM-output-directory]", Audio::DecodeBank},
        {"pitch", "pitch bank.bnk", Audio::InspectPitch},
        {"volume", "volume bank.bnk", Audio::InspectVolume},
        {"rain", "rain rain.bnk [hs]", Audio::CheckRain},
        {"play-bank", "play-bank bank.bnk slot", Audio::PlayBank},
        {"engine", "engine extracted-car-directory fallback-sfx-directory [--pan|--nearby]", Audio::CheckEngine},
        {"bank-assets", "bank-assets extracted-car-directory sfx-directory", Audio::CheckBankAssets},
        {"track", "track 3|4 track.frd", Audio::CheckTrackSound},
        {"voices", "voices bank.bnk", Audio::CheckVoicePool},
        {"nfs3-engine", "nfs3-engine car.bnk [--play]", Audio::CheckNFS3Engine},
        {"nfs3-music", "nfs3-music song.mus [--play]", Audio::CheckNFS3Music},
        {"skid", "skid gen.bnk", Audio::CheckSkid},
    };
    return RunCommands(argc, argv, commands);
}
