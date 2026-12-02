#include <Shared/Audio/EaAudioStream.h>
#include <iostream>

namespace OpenNFS::Tools::Audio {

    int DecodeStream(int argc, char **argv) {
        try {
            if (argc < 2 || argc > 3)
                throw std::runtime_error("Usage: AudioTool decode input.asf [output.s16le]");
            LibOpenNFS::Shared::EaAudioStream stream(argv[1]);
            std::ofstream output;
            if (argc == 3) {
                output.open(argv[2], std::ios::binary);
                if (!output)
                    throw std::runtime_error("Cannot open PCM output");
            }
            std::vector<std::int16_t> samples;
            std::uint64_t frames = 0;
            do {
                while (stream.ReadBlock(samples)) {
                    frames += samples.size() / stream.Format().channels;
                    if (argc == 3)
                        for (auto const sample : samples) {
                            auto const bits = static_cast<std::uint16_t>(sample);
                            char const bytes[2] = {static_cast<char>(bits & 255), static_cast<char>(bits >> 8)};
                            output.write(bytes, 2);
                        }
                }
            } while (stream.NextSection());
            if (argc == 3 && !output)
                throw std::runtime_error("Cannot write PCM output");
            stream.Rewind();
            if (!stream.ReadBlock(samples))
                throw std::runtime_error("Cannot rewind audio stream");
            std::cout << "rate=" << stream.Format().sampleRate << " channels=" << stream.Format().channels << " frames=" << frames << '\n';
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
