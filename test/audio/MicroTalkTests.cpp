#include <Shared/Audio/MicroTalk.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>

int main() {
    using LibOpenNFS::Shared::DecodeMicroTalk;
    try {
        // Synthetic bitstream only; no game samples are embedded in tests.
        std::vector<std::uint8_t> encoded(1024);
        auto const full = DecodeMicroTalk(encoded, 432, 0, 0);
        auto const tail = DecodeMicroTalk(encoded, 17, 0, 0);
        if (full.size() != 432 || tail.size() != 17 || !std::equal(tail.begin(), tail.end(), full.begin()))
            throw std::runtime_error("Partial MicroTalk frame changed declared samples");
        auto const loop = DecodeMicroTalk(encoded, 34, 17, 512);
        if (!std::equal(loop.begin(), loop.begin() + 17, loop.begin() + 17))
            throw std::runtime_error("MicroTalk loop stream did not reset decoder history");
        bool rejected = false;
        try {
            (void)DecodeMicroTalk(std::span(encoded).first(1), 432, 0, 0);
        } catch (std::runtime_error const &) {
            rejected = true;
        }
        if (!rejected)
            throw std::runtime_error("Truncated MicroTalk silently padded a whole frame");
        rejected = false;
        try {
            (void)DecodeMicroTalk(encoded, 432, 17, 1024);
        } catch (std::runtime_error const &) {
            rejected = true;
        }
        if (!rejected)
            throw std::runtime_error("MicroTalk accepted out-of-range loop pointer");
        std::cout << "MicroTalk frame, reset and bounds tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
