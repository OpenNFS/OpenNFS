#include "../../src/UI/HudLayout.h"
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>

int main(int argc, char **argv) {
    using namespace OpenNFS;
    try {
        if (argc == 3) {
            auto const layout = HudLayout::Load(argv[1], std::string(argv[2]) == "3" ?
                HudRectangleEncoding::Corners : HudRectangleEncoding::PositionAndSize);
            std::cout << layout.Rectangles().size() << " HUD elements\n";
            return 0;
        }
        auto require = [](bool value) { if (!value) throw std::runtime_error("HUD layout mismatch"); };
        std::istringstream nfs3("RacerTime: (0.1,0.2) - (.3,.4)\nHidden: (0,0) - (0,0)\n");
        auto const first = HudLayout::Read(nfs3, HudRectangleEncoding::Corners);
        require(std::abs(first.Find("RacerTime")->width - .2f) < .00001f);
        require(first.Find("Hidden")->height == 0 && !first.Find("Absent"));
        std::istringstream nfs4("Speedometer: (0.132812,0) - (0.128125,0.158333)\n");
        auto const second = HudLayout::Read(nfs4, HudRectangleEncoding::PositionAndSize);
        require(second.Find("Speedometer")->width == .128125f);
        for (auto const *bad : {"", "A: (0,0) - (-1,1)", "A: (nan,0) - (1,1)",
                               "A: (0,0) - (1,1)\nA: (0,0) - (1,1)", "A: (0garbage,0) - (1,1)"}) {
            bool rejected = false;
            std::istringstream input(bad);
            try { HudLayout::Read(input, HudRectangleEncoding::PositionAndSize); }
            catch (std::exception const &) { rejected = true; }
            require(rejected);
        }
        std::cout << "Original HUD rectangle formats and malformed input checks passed\n";
        return 0;
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
