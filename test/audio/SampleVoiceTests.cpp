#include "../../src/Audio/SampleVoice.h"
#include <array>
#include <iostream>

int main() {
    using namespace OpenNFS;
    try {
        auto require = [](bool value, char const *message) {
            if (!value)
                throw std::runtime_error(message);
        };
        PcmSample loop({22050, 1, 3}, {16384, 0, -32768}, 1, 3);
        SampleVoice voice;
        voice.Start(loop);
        std::array<float, 16> output{};
        voice.Mix(output, 22050, 2048, 1, 1);
        std::array<float, 8> const expected{.5f, .25f, 0, -.5f, -1, -.5f, 0, -.5f};
        for (unsigned i = 0; i < 8; ++i)
            require(output[i * 2] == expected[i] && output[i * 2 + 1] == expected[i], "Fractional loop or mono expansion changed");
        require(voice.Playing() && voice.Position() == 2, "Loop lost fractional playback position");
        std::array<float, 2> pitched{};
        voice.Mix(pitched, 22050, 4096, 1, 1);
        require(pitched[0] == -1 && voice.Position() == 1, "Pitch change restarted sample or skipped loop");
        PcmSample oneShot({22050, 2, 2}, {16384, -16384, 0, 8192});
        voice.Start(oneShot);
        output.fill(.1f);
        voice.Mix(output, 22050, 4096, 1, .5f);
        require(std::abs(output[0] - .6f) < 1e-6f && std::abs(output[1] + .15f) < 1e-6f && std::abs(output[3] - .225f) < 1e-6f &&
                    output[4] == .1f && !voice.Playing(),
                "Stereo mixing or one-shot completion changed");
        voice.Start(loop);
        voice.Mix(output, 1, 65535, 0, 0);
        require(voice.Position() >= 1 && voice.Position() < 3, "Large rate step escaped loop");
        voice.Stop();
        auto const stopped = output;
        voice.Mix(output, 22050, 4096, 1, 1);
        require(output == stopped, "Stopped voice changed output");
        bool rejected = false;
        try {
            PcmSample invalid({22050, 1, 3}, {0, 0, 0}, 2, 4);
        } catch (std::invalid_argument const &) {
            rejected = true;
        }
        require(rejected, "Invalid loop accepted");
        std::cout << "Sample voice loop, pitch, stereo, completion and bounds tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
