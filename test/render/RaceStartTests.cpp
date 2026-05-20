#include "../../src/Race/NFS3/RaceStart.h"
#include <array>
#include <iostream>
#include <stdexcept>

int main() {
    using namespace OpenNFS::NFS3;
    try {
        auto require = [](bool value, char const *message) {
            if (!value) throw std::runtime_error(message);
        };
        RaceStartState state;
        std::array<StartSignal, 4> const signals{StartSignal::Three, StartSignal::Two, StartSignal::One, StartSignal::Go};
        std::array<std::uint32_t, 4> const colours{0xffcf0000, 0xffcf7700, 0xffcfcf00, 0xff007f40};
        unsigned events = 0;
        for (int tick = 0; tick < 600; ++tick) {
            auto event = StepRaceStart(state, tick);
            bool const boundary = tick >= 320 && tick <= 512 && tick % 64 == 0;
            require(event.has_value() == boundary, "emit exactly once at each countdown boundary");
            if (event) {
                require(event->signal == signals[events] && event->soundIndex == events && event->colour == colours[events],
                        "original signal, sound and material order");
                ++events;
            }
            require(!StepRaceStart(state, tick), "repeated clock samples must not replay sounds");
            require(state.running == (tick >= 512), "release driving at tick 512");
        }
        require(events == 4, "complete countdown");
        state = {};
        auto skipped = StepRaceStart(state, 512);
        require(skipped && skipped->signal == StartSignal::Go && state.running, "late entry starts immediately");
        std::cout << "Race start boundaries passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
