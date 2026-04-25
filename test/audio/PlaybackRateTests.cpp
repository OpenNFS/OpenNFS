#include "../../src/Audio/NFS4/BankPitch.h"
#include "../../src/Audio/NFS4/PlaybackRate.h"
#include <iostream>
#include <stdexcept>

int main() {
    using namespace OpenNFS::NFS4;
    try {
        auto require = [](bool value, char const *message) {
            if (!value)
                throw std::runtime_error(message);
        };
        require(CentsToPlaybackRate(0) == 4096 && CentsToPlaybackRate(1200) == 8192 && CentsToPlaybackRate(-1200) == 2048,
                "Original octave rates changed");
        // Cached pitch survives changes in controls until explicitly invalidated.
        auto const cached = UpdatePlaybackRate({4096, 0}, 1200, 1200, 127, 1200, 127, true, 2048);
        require(cached.pitchRate == 4096 && cached.playbackRate == 2048, "Pitch cache or rate multiplier changed");
        auto const rebuilt = UpdatePlaybackRate({}, 1200, 1200, 64, 1200, 64, true, 4096);
        require(rebuilt.pitchRate == 8192 && rebuilt.playbackRate == 8192, "Neutral modulation shifted pitch");
        auto const zero = UpdatePlaybackRate({}, 0, 0, 0, 0, 0, false, 0);
        require(zero.pitchRate == 4096 && zero.playbackRate == 0, "Zero multiplier discarded cached pitch");
        BankPitch bankPitch;
        bankPitch.pitchDepthCents = 1200;
        require(bankPitch.Rate(72, 64, 0, 4096).playbackRate == 8192, "Requested note ignored bank root note");
        bankPitch.pitchCurve.assign(128, 0);
        require(bankPitch.Rate(72, 64, 0, 4096).playbackRate == 4096, "Mapped control did not lower pitch by one octave");
        bankPitch.modulationCurve = {0};
        bankPitch.modulationDepthCents = 1200;
        require(bankPitch.Rate(72, 64, 0, 4096).playbackRate == 2048, "Modulation curve did not lower pitch by one octave");
        std::cout << "Playback rate octave, cache, modulation and multiplier tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
