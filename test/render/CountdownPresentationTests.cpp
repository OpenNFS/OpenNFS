#include "../../src/Race/NFS3/CountdownPresentation.h"
#include <iostream>
#include <stdexcept>

int main() {
    using namespace OpenNFS::NFS3;
    try {
        auto require = [](bool value, char const *message) { if (!value) throw std::runtime_error(message); };
        std::array<float, 1> const digit{40.f};
        require(!PresentCountdown(288, StartSignal::Three, 0, 0, 640, 480, false, digit).visible,
                "countdown hidden through tick 288");
        require(!PresentCountdown(320, StartSignal::None, 0, 0, 640, 480, false, digit).visible,
                "no glyph before a signal exists");
        auto frame = PresentCountdown(321, StartSignal::Three, 0, 0, 640, 480, false, digit);
        require(frame.visible && frame.scale == 63.f / 32.f && frame.depth == 30.f && frame.x == 281 && frame.y == 160,
                "first visible numeric frame uses original placement and extrusion");
        frame = PresentCountdown(383, StartSignal::Three, 0, 0, 640, 480, false, digit);
        require(frame.scale == 1.f / 32.f, "numeric glyph shrinks before the next signal");
        frame = PresentCountdown(384, StartSignal::Two, 0, 0, 640, 480, false, digit);
        require(frame.visible && frame.scale == 0.f, "signal boundary has zero scale");
        std::array<float, 2> const go{40.f, 45.f};
        frame = PresentCountdown(512, StartSignal::Go, 0, 0, 640, 480, false, go);
        require(frame.x == 235 && frame.y == 160 && frame.scale == 2.f, "GO measures both glyphs");
        auto const split = PresentCountdown(512, StartSignal::Go, 0, 240, 640, 240, true, go);
        require(split.scale == 1.f && split.x == 278 && split.y == 320, "split-screen placement");
        require(!PresentCountdown(544, StartSignal::Go, 0, 0, 640, 480, false, go).visible,
                "GO ends at tick 544");
        std::cout << "Countdown presentation boundaries passed\n";
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
