#include <Shared/Audio/EaSoundBank.h>
#include <fstream>
#include <iostream>

namespace OpenNFS::Tools::Audio {

    int DecodeBank(int argc, char **argv) {
        try {
            if (argc < 2 || argc > 3)
                throw std::runtime_error("Usage: AudioTool bank bank.bnk [PCM-output-directory]");
            LibOpenNFS::Shared::EaSoundBank bank(argv[1]);
            if (argc == 3)
                std::filesystem::create_directories(argv[2]);
            for (std::size_t slot = 0; slot < bank.Sounds().size(); ++slot) {
                if (bank.Sounds()[slot].empty())
                    continue;
                auto const &sound = bank.Sounds()[slot].front();
                std::cout << slot << '\t' << sound.codec << '\t' << sound.format.sampleRate << '\t' << sound.format.channels << '\t'
                          << sound.format.sampleFrames << '\t' << sound.loopStart << '\t' << sound.loopEnd << '\n';
                if (sound.codec == 0 || sound.codec == 7 || sound.codec == 9) {
                    auto const samples = bank.Decode(slot);
                    if (argc == 3) {
                        std::ofstream output(std::filesystem::path(argv[2]) / (std::to_string(slot) + ".pcm"), std::ios::binary);
                        for (auto sample : samples) {
                            auto const value = static_cast<std::uint16_t>(sample);
                            char const bytes[2] = {static_cast<char>(value & 255), static_cast<char>(value >> 8)};
                            output.write(bytes, 2);
                        }
                        if (!output)
                            throw std::runtime_error("Cannot write bank PCM output");
                    }
                }
            }
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
