#include <Shared/Audio/MusicSequence.h>
#include <stdexcept>

int main() {
    using LibOpenNFS::Shared::MusicSequence;
    auto require = [](bool ok) { if (!ok) throw std::runtime_error("Music sequence regression"); };
    std::vector<std::uint8_t> bytes(12 + 28 * 2 + 8);
    bytes[0]='P'; bytes[1]='F'; bytes[2]='D'; bytes[3]='x'; bytes[6]=2; bytes[7]=16;
    bytes[13]=2;
    bytes[16]=0; bytes[17]=49; bytes[18]=0;
    bytes[19]=50; bytes[20]=100; bytes[21]=1;
    bytes[75]=128; // Second section offset is big-endian 128.
    auto const graph = MusicSequence::Parse(bytes);
    require(graph.sections[1].offset == 128);
    require(graph.Next(0, 0) == 0 && graph.Next(0, 49) == 0);
    require(graph.Next(0, 50) == 1 && graph.Next(0, 100) == 1);
    require(!graph.Next(1, 50) && !graph.Next(0, 101));
    for (unsigned mutation = 0; mutation < 4; ++mutation) {
        auto bad = bytes;
        if (mutation == 0) bad.pop_back();
        if (mutation == 1) bad[21]=2;
        if (mutation == 2) bad[13]=9;
        if (mutation == 3) bad[5]=2;
        bool rejected = false;
        try { (void)MusicSequence::Parse(bad); } catch (std::runtime_error const &) { rejected = true; }
        require(rejected);
    }
}
