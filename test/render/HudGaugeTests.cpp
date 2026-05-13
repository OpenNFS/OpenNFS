#include "../../src/UI/HudGauges.h"
#include <iostream>
#include <stdexcept>

int main() {
    using namespace OpenNFS::HudGauges;
    try {
        auto require = [](bool value) { if (!value) throw std::runtime_error("HUD gauge mismatch"); };
        require(TachometerFace(0) == 400 && TachometerFace(20000) == 900);
        // Every original strict threshold, on either side of the integer RPM division.
        for (int face = 400; face < 900; face += 50) {
            int const threshold = face * 10 + 251;
            int const firstRpm = (threshold * 6 + 4) / 5;
            require(TachometerFace(firstRpm - 1) == face);
            require(TachometerFace(firstRpm) == face + 50);
        }
        auto const stopped = HighStakesNeedle(GaugeKind::Speedometer, 0, 0, 0, 64, 64);
        require(std::abs(stopped[0].x - 32.f) < .0001f);
        require(std::abs(stopped[0].y - 58.666668f) < .0001f);
        // Horizontal needles used to require a special division-by-zero case.
        for (float speed : {33.52854f, 67.05708f, 100.58562f}) {
            for (auto const &point : HighStakesNeedle(GaugeKind::Speedometer, speed, 0, 0, 64, 64))
                require(std::isfinite(point.x) && std::isfinite(point.y));
        }
        std::cout << "HUD redline texture boundaries and needle geometry passed\n";
        return 0;
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
