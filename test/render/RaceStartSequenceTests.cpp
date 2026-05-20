#include "../../src/Race/NFS3/RaceStartSequence.h"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

int main() {
    using namespace OpenNFS::NFS3;
    try {
        auto require = [](bool v, char const *m) { if (!v) throw std::runtime_error(m); };
        for (unsigned framesPerSecond : {16u, 32u, 64u, 128u, 256u}) {
            RaceStartSequence sequence;
            std::vector<unsigned> events;
            float simulated = 0.f;
            auto emit = [&](StartSignalEvent const &event) { events.push_back(event.soundIndex); };
            for (unsigned i = 0; i < 10 * framesPerSecond; ++i)
                simulated += sequence.Advance(1.f / framesPerSecond, emit);
            require(events == std::vector<unsigned>{0, 1, 2, 3}, "signal order independent of frame rate");
            require(simulated == 2.f && !sequence.Waiting(), "only time after GO reaches driving simulation");
            require(sequence.Frame().tick == 544, "presentation clock ends after GO");
        }
        RaceStartSequence sequence;
        unsigned events = 0;
        auto emit = [&](StartSignalEvent const &) { ++events; };
        require(sequence.Advance(7.875f, emit) == 0.f && events == 3, "wait through One");
        require(sequence.Advance(.25f, emit) == .125f && events == 4, "split frame at GO without losing time");
        require(sequence.Advance(0.f, emit) == 0.f && sequence.Advance(-1.f, emit) == 0.f &&
                sequence.Advance(std::numeric_limits<float>::infinity(), emit) == 0.f && events == 4,
                "invalid or paused time does not advance the clock");
        std::cout << "Race start clock and handoff passed\n";
    } catch (std::exception const &e) { std::cerr << e.what() << '\n'; return 1; }
}
