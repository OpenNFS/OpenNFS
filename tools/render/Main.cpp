#include "../CommandLine.h"
#include "Commands.h"

int main(int argc, char **argv) {
    using namespace OpenNFS::Tools;
    constexpr Command commands[]{
        {"clouds", "clouds settings horizon-archive [NFS3-sky-archive] output.ppm", Render::CaptureClouds},
        {"countdown", "countdown output-directory (run from build/)", Render::CaptureCountdown},
        {"weather", "weather weather.fsh output-directory [hs] (run from build/)", Render::CaptureWeather},
        {"menu",
         "menu modern|compact|classic|modern-track|classic-track|modern-dropdown|classic-dropdown output.ppm [NFS3-car-path], or loading "
         "output.ppm [stage]",
         Render::CaptureMenu},
        {"track-model", "track-model 3|4 track output.ppm rotation-steps", Render::CaptureTrackModel},
        {"skids", "skids sfx.fsh output.ppm [--nfs3]", Render::CaptureSkids},
        {"hud", "hud 3|4 digital|analog 4:3|wide output.ppm", Render::CaptureHUD},
    };
    return RunCommands(argc, argv, commands);
}
