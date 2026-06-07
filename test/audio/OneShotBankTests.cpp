#include "../../src/Audio/OneShotBank.h"
#include "../../src/Audio/NFS3/RainSound.h"
#include <fstream>
#include <iostream>
#include <limits>

int main(int argc, char **argv) {
    auto const path = std::filesystem::temp_directory_path() / "opennfs-one-shot-test.bnk";
    try {
        auto require = [](bool value, char const *message) { if (!value) throw std::runtime_error(message); };
        std::vector<std::uint8_t> bytes(20);
        bytes[0] = 'B'; bytes[1] = 'N'; bytes[2] = 'K'; bytes[3] = 'l'; bytes[4] = 2; bytes[6] = 2;
        bytes[16] = 4; // Empty slot 0; slot 1 header follows its relative pointer.
        std::vector<std::uint8_t> header{'P','T',0,0,0xfd,0x82,1,1,0x85,1,2,0x86,1,0,0x87,1,1,
            0x88,4,0,0,0,0,0x83,1,0,0xff};
        header[22] = static_cast<std::uint8_t>(bytes.size() + header.size());
        bytes.insert(bytes.end(), header.begin(), header.end());
        bytes.insert(bytes.end(), {0, 64, 0, 32});
        { std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<char const *>(bytes.data()), bytes.size()); }
        OpenNFS::OneShotBank source{LibOpenNFS::Shared::EaSoundBank(path)};
        require(!source.Play(0) && !source.Play(2), "absent and invalid slots rejected");
        require(!source.Play(1, std::numeric_limits<float>::quiet_NaN()), "non-finite gain rejected");
        require(source.Play(1, .5f), "valid command accepted");
        std::array<float, 16> output;
        source.Render(output);
        require(output[0] > 0 && output[0] == output[1], "mono speech reaches both output channels");
        source.Render(output);
        require(std::all_of(output.begin(), output.end(), [](float v) { return v == 0.f; }),
                "one-shot ignores bank loop metadata and terminates");
        require(!source.PlayStereo(1,-1,1) && !source.PlayStereo(1,1,std::numeric_limits<float>::infinity()),
                "invalid stereo gains rejected");
        require(source.PlayStereo(1,.5f,0.f), "stereo effect command accepted");
        source.Render(output);
        require(output[0]>0 && output[1]==0, "effect pan reaches only the requested output channel");
        auto const left=OpenNFS::NFS3::RainSoundGains(119,0xc000);
        auto const right=OpenNFS::NFS3::RainSoundGains(119,0x3fff);
        require(left[0]>0 && left[1]==0 && right[0]==0 && right[1]==left[0], "original angular pan endpoints");
        for (unsigned round = 0; round < 3; ++round) {
            for (unsigned i = 0; i < 32; ++i) require(source.Play(1), "queue accepts capacity across wrap");
            require(!source.Play(1), "full queue reports failure without overwriting unread commands");
            source.Render(output);
            require(output[0] > 0, "queued requests rendered");
        }
        if (argc == 2) {
            OpenNFS::OneShotBank speech{LibOpenNFS::Shared::EaSoundBank(argv[1])};
            std::array<float, 2048> block;
            for (unsigned slot = 0; slot < 4; ++slot) {
                require(speech.Play(slot), "countdown slot available");
                std::size_t audible = 0;
                for (unsigned i = 0; i < 100; ++i) {
                    speech.Render(block);
                    audible += std::count_if(block.begin(), block.end(), [](float v) { return v != 0.f; });
                }
                require(audible > 0, "installed countdown sample produces nonzero PCM");
                require(std::all_of(block.begin(), block.end(), [](float v) { return v == 0.f; }), "speech finishes");
                std::cout << "Slot " << slot << ": " << audible << " nonzero output samples\n";
            }
        }
        std::filesystem::remove(path);
        std::cout << "One-shot playback tests passed\n";
    } catch (std::exception const &error) {
        std::filesystem::remove(path);
        std::cerr << error.what() << '\n'; return 1;
    }
}
